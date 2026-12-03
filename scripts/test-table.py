#!/usr/bin/env python3
"""Combines every team member's test cases into one table.

Collects:
  - backend GoogleTest cases   (TEST / TEST_F in backend/tests)
  - frontend Vitest cases      (it / test in frontend/src, with their describe blocks)
  - API script checks          (check "..." in scripts/api-smoke.sh and scripts/api-probe.sh)
  - performance checks         (time_it "..." in scripts/perf/run-perf.sh)

and writes docs/test-table.md and docs/test-table.csv. "Added by" is the git
author who first committed the test file (or this checkout's git user for
files not committed yet).

Results are optional. Without them every row says "not run":
  --gtest-json FILE   from ./swapcycle_tests --gtest_output=json:FILE
  --vitest-json FILE  from npx vitest run --reporter=json --outputFile=FILE
  --perf-log FILE     the output of scripts/perf/run-perf.sh

  python scripts/test-table.py --gtest-json g.json --vitest-json v.json --perf-log perf.txt
Standard library only.
"""
import argparse
import csv
import datetime
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NOT_RUN = "not run"


def rel(path):
    return os.path.relpath(path, ROOT).replace(os.sep, "/")


def git(*args):
    try:
        out = subprocess.run(["git", "-C", ROOT, *args], capture_output=True, text=True, check=False).stdout
    except OSError:
        return ""
    return out.strip()


_authors = {}


def added_by(path):
    if path not in _authors:
        history = git("log", "--follow", "--diff-filter=A", "--format=%an", "--", path).splitlines()
        _authors[path] = history[-1] if history else (git("config", "user.name") or "unknown")
    return _authors[path]


def words(camel):
    """TwoWayRanksAboveAThreeWay -> Two way ranks above a three way."""
    spaced = re.sub(r"(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", " ", camel)
    return spaced[:1].upper() + spaced[1:].lower()


def walk(folder, suffixes):
    for base, dirs, files in os.walk(folder):
        dirs[:] = sorted(d for d in dirs if d not in ("node_modules", "dist", "build"))
        for name in sorted(files):
            if name.endswith(suffixes):
                yield os.path.join(base, name)


# ---- backend -----------------------------------------------------------------

def gtest_results(path):
    if not path:
        return None
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    results = {}
    for suite in data.get("testsuites", []):
        for case in suite.get("testsuite", []):
            if case.get("status") != "RUN" or case.get("result") == "SKIPPED":
                outcome = "skipped"
            else:
                outcome = "fail" if case.get("failures") else "pass"
            results[(suite["name"], case["name"])] = outcome
    return results


def backend_rows(results):
    rows = []
    pattern = re.compile(r"^TEST(?:_F)?\(\s*(\w+)\s*,\s*(\w+)\s*\)", re.M)
    for path in walk(os.path.join(ROOT, "backend", "tests"), (".cc",)):
        text = open(path, encoding="utf-8").read()
        module = rel(path).split("/")[2]
        for suite, name in pattern.findall(text):
            kind = "Performance" if "Performance" in suite else "Unit / service"
            result = NOT_RUN if results is None else results.get((suite, name), "missing")
            rows.append(dict(area="Backend", module=module, file=rel(path), kind=kind,
                             case=f"{words(suite.removesuffix('Test'))}: {words(name)}",
                             ref=f"{suite}.{name}", result=result))
    return rows


# ---- frontend ----------------------------------------------------------------

STRING = r"""(?P<q>['"`])(?P<title>(?:\\.|(?!(?P=q)).)*)(?P=q)"""


def vitest_results(path):
    """[(file, "describe > test", outcome)] in run order, or None."""
    if not path:
        return None
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    cases = []
    for file_result in sorted(data.get("testResults", []), key=lambda r: r["name"]):
        name = rel(os.path.normpath(file_result["name"]))
        for case in file_result.get("assertionResults", []):
            full = " > ".join(case.get("ancestorTitles", []) + [case["title"]])
            status = case.get("status")
            cases.append((name, full, {"passed": "pass", "failed": "fail"}.get(status, status or "missing")))
    return cases


def frontend_case_row(path, full, result):
    parts = path.split("/")
    return dict(area="Frontend", module=parts[2] if len(parts) > 3 else "src", file=path,
                kind="Page" if path.endswith(".tsx") else "Unit", case=full, ref=os.path.basename(path),
                result=result)


def frontend_rows(results):
    """From the Vitest results when given (they include it.each cases), else from the source."""
    if results is not None:
        return [frontend_case_row(path, full, outcome) for path, full, outcome in results]
    rows = []
    block = re.compile(r"^(\s*)(describe|it|test)(?:\.\w+)?\(\s*" + STRING)
    for path in walk(os.path.join(ROOT, "frontend", "src"), (".test.ts", ".test.tsx")):
        stack = []  # (indent, title)
        for line in open(path, encoding="utf-8"):
            match = block.match(line)
            if not match:
                continue
            indent, keyword, title = len(match.group(1)), match.group(2), match.group("title")
            while stack and stack[-1][0] >= indent:
                stack.pop()
            if keyword == "describe":
                stack.append((indent, title))
                continue
            rows.append(frontend_case_row(rel(path), " > ".join([t for _, t in stack] + [title]), NOT_RUN))
    return rows


# ---- scripts -----------------------------------------------------------------

def script_rows(path, area, kind, pattern, results=None):
    rows = []
    full = os.path.join(ROOT, path)
    if not os.path.exists(full):
        return rows
    for name in re.findall(pattern, open(full, encoding="utf-8").read(), re.M):
        result = NOT_RUN if results is None else results.get(name, "missing")
        rows.append(dict(area=area, module="scripts", file=path, kind=kind, case=name,
                         ref=os.path.basename(path), result=result))
    return rows


def perf_results(path):
    if not path:
        return None
    results = {}
    for line in open(path, encoding="utf-8"):
        match = re.match(r"(PASS|FAIL) (.+?)(?:: slowest ([\d.]+)s of \d+ \(target ([\d.]+)s\)| \(HTTP (\d+)\))$",
                         line.strip())
        if not match:
            continue
        outcome, name, slowest, target, http = match.groups()
        detail = f"{float(slowest):.2f} s, target {target} s" if slowest else f"HTTP {http}"
        results[name] = f"{outcome.lower()} ({detail})"
    return results


# ---- output ------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--gtest-json")
    parser.add_argument("--vitest-json")
    parser.add_argument("--perf-log")
    parser.add_argument("--out", default=os.path.join(ROOT, "docs", "test-table"))
    args = parser.parse_args()

    rows = backend_rows(gtest_results(args.gtest_json))
    rows += frontend_rows(vitest_results(args.vitest_json))
    rows += script_rows("scripts/api-smoke.sh", "API (end to end)", "Smoke", r'^check "([^"]+)"')
    rows += script_rows("scripts/api-probe.sh", "API (end to end)", "Abuse probe", r'^check "([^"]+)"')
    rows += script_rows("scripts/perf/run-perf.sh", "Performance (real DB)", "Timing",
                        r'^time_it "([^"]+)"', perf_results(args.perf_log))

    prefixes = {"Backend": "BE", "Frontend": "FE", "API (end to end)": "API", "Performance (real DB)": "PERF"}
    counters = {}
    for row in rows:
        prefix = prefixes[row["area"]]
        counters[prefix] = counters.get(prefix, 0) + 1
        row["id"] = f"{prefix}-{counters[prefix]:03d}"
        row["added_by"] = added_by(row["file"])

    columns = ["id", "area", "module", "kind", "case", "file", "ref", "added_by", "result"]
    headers = ["ID", "Area", "Module", "Type", "Test case", "File", "Reference", "Added by", "Result"]
    with open(args.out + ".csv", "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(headers)
        for row in rows:
            writer.writerow([row[c] for c in columns])

    def cell(value):
        return str(value).replace("|", "\\|").replace("\n", " ")

    summary = {}
    for row in rows:
        entry = summary.setdefault(row["area"], {"total": 0, "pass": 0, "fail": 0, NOT_RUN: 0, "other": 0})
        entry["total"] += 1
        outcome = row["result"].split(" ")[0]
        entry[outcome if outcome in ("pass", "fail") else (NOT_RUN if row["result"] == NOT_RUN else "other")] += 1

    lines = [
        "# SwapCycle test table",
        "",
        "Every automated test case in the project, from every module, in one place. Generated by",
        "`scripts/test-table.py` on " + datetime.date.today().isoformat() + "; do not edit by hand, re-run the script.",
        "The same rows are in `docs/test-table.csv` for spreadsheets.",
        "",
        "| Area | Cases | Pass | Fail | Not run |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]
    for area, entry in summary.items():
        lines.append(f"| {area} | {entry['total']} | {entry['pass']} | {entry['fail']} | {entry[NOT_RUN]} |")
    lines += ["", "| " + " | ".join(headers) + " |", "| " + " | ".join("---" for _ in headers) + " |"]
    for row in rows:
        lines.append("| " + " | ".join(cell(row[c]) for c in columns) + " |")
    with open(args.out + ".md", "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")

    print(f"{len(rows)} test cases -> {rel(args.out)}.md / .csv")
    failed = [r for r in rows if r["result"].startswith("fail") or r["result"] == "missing"]
    for row in failed:
        print(f"  {row['result'].upper()}: {row['id']} {row['ref']} {row['case']}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
