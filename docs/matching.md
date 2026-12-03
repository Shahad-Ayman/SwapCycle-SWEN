# Matching

How SwapCycle finds swaps, ranks them, explains them, recommends books, and how fast it is.
Code: `backend/src/modules/matching/` and `backend/src/jobs/MatchingJob.*`. API: `/matches`, `/matches/{matchId}`
and `/recommendations` in `docs/api/openapi.yaml`.

## 1. What counts as a match

Matching looks only at **available** copies (`status = AVAILABLE`, not deleted) and **open** wish list entries
(`fulfilled_at IS NULL`). A copy *satisfies* a wish when all of these hold:

| Rule | Detail |
| --- | --- |
| Not your own book | A reader is never matched with a copy they own. |
| Title wish | Same title after trimming, collapsing spaces and lower-casing. If the wish names an author, the author must match too. |
| Interest wish | The copy's genre is the genre the reader asked for. |
| Language | If the wish names a language, the copy must be in it. |
| Condition | The copy's condition is at least the wish's minimum (New > Like new > Good > Fair > Poor). |

Reader A *can give to* reader B when one of A's copies satisfies one of B's wishes. When several do, the best
pair is used: a title match beats an interest match, then higher wish priority, better condition, the older wish,
and finally the copy and wish ids so the choice is always the same.

## 2. Cycles

- **Direct swap (2-way):** A gives to B and B gives to A.
- **Three-way swap:** A gives to B, B gives to C, C gives to A, with three different readers and no direct swap needed.

Longer cycles are not searched: they are hard to coordinate and fall apart easily. To keep one reader's search
quick on a busy campus, at most 500 three-way swaps are collected per reader (`CycleLimits`).

**Match id (dedupe key).** The legs are rotated so the lowest reader id comes first, written as
`giverId:copyId|giverId:copyId|...`, and hashed with SHA-256. The hex digest is the match id. The same swap therefore
has the same id whichever reader finds it, and it changes as soon as a different book is involved.

## 3. Ranking and fairness

Each swap gets a score; higher is shown first.

| Part | Points |
| --- | --- |
| Per leg: book fit | Title match 20, interest match 8 |
| Per leg: wish priority | High 6, Medium 3, Low 0 |
| Per leg: condition above the minimum | 1 per step, up to 4 |
| Leg points | **Averaged** over the legs (×10), so a 3-way swap is not favoured just for having more legs |
| Direct swap | +15 (fewer people to coordinate) |
| Exchange area | +10 if every copy is in the same area, +4 if at least two are |
| Waiting time | +1 per 6 days the oldest wish has waited, up to +5 |

Bonuses are multiplied by 10 and added to the leg average. Ties are broken by the match id (a hash).

**Fairness rules** (also in `MatchRanker.h`):

- Only facts about the swap are scored: book fit, priority, condition, areas and wish age.
- Nothing about the reader's account is used: not account age, number of exchanges, reviews or name. A new reader
  with no history ranks exactly like anyone else with the same books and wishes
  (`MatchRankerTest.WhoTheReadersAreDoesNotChangeTheScore`).
- Every reader is searched with the same rules and limits.

## 4. Reasons

Every hand-over carries the reasons it works, written for the reader viewing it (`MatchExplainer`):

- “Title” is on Ali's wish list. / It is on your wish list.
- Ali is looking for Fantasy books.
- It is in Arabic, the language Ali asked for.
- Its condition (Good) meets Ali's minimum of Fair.

Each swap also has a one-sentence summary, e.g. “A three-way swap: no direct swap works between you, Ali and Noor,
but if each of you gives one book, everyone receives a book they asked for.” Names are display names only; no
e-mail or exact location is ever returned, only the general exchange area.

## 5. Recommendations

`GET /recommendations` suggests available books that are not on a swap yet. Points:

| Signal | Points |
| --- | --- |
| Title on your wish list | 50 |
| Genre you asked for on your wish list | 25 |
| One of your profile interests | 15 |
| Same author as a book you received before | 12 |
| Otherwise, same genre as a book you received before | 6 |

Only books with at least one of those signals are shown. Then +4 if the language is one you know (from your wishes
or past books) and +3 if it is in your meeting area. Ties: newer listing first. Your own books are never
recommended. Past exchanges come from `ExchangeHistorySource`; it is empty until the exchange module provides it, so
for now recommendations use wishes and interests only.

## 6. The matching job

`MatchingJob` runs 10 seconds after start-up and then every `MATCHING_INTERVAL_SECONDS` (default 300, allowed
60 to 86400). A run never overlaps the previous one. Each run:

1. Builds a fresh snapshot of available copies and open wishes.
2. Records each reader's **10 best** swaps (each swap once) in `match_suggestions` and
   `match_suggestion_participants` (migration 010). Recording every possible swap would be millions of rows on a busy
   campus; the pages compute the full list live, so nothing is lost.
3. Closes suggestions that were not found in this run (`closed_at`), e.g. after a book is withdrawn.
4. Claims participants not yet notified and passes them to `MatchNotifier`. Each reader is told about a swap once.
   Until the notifications module exists, `LoggingMatchNotifier` only logs one line per notice with the swap size (never names, ids or titles).

The pages do not depend on the job: `GET /matches` searches the current snapshot (cached for 15 seconds), so a
reader sees new swaps immediately and never sees a swap whose book was withdrawn.

## 7. Performance

Targets from the non-functional requirements: **matching responds within 5 seconds, search within 3 seconds.**

Data: 3,000 readers, 15,000 available listings of 2,000 titles, 3,000 reserved or withdrawn listings, about 23,000
open wishes (half exact titles, half genre interests, which create the most edges).

**In memory** (`backend/tests/matching/MatchingPerformanceTest.cc`, runs in CI):

| Check | Result (3 Dec 2026) | Target |
| --- | --- | --- |
| Build the graph | 0.02 s | |
| One reader's swaps, ranked and explained (slowest of 50 readers, 2,145 swaps) | 0.03 s | 5 s |
| Job: top 10 for every reader, 1,000 readers (CI size) | 9.8 s | 30 s in CI |
| Job: top 10 for every reader, 3,000 readers | 68 s, 20,004 swaps | well inside the 300 s interval |

**Against PostgreSQL and the real backend** (`scripts/perf/run-perf.sh`, slowest of 5 requests, Docker Desktop on
a Windows laptop):

| Request | Slowest | Target |
| --- | --- | --- |
| `GET /search/books` (no filters) | 0.09 s | 3 s |
| `GET /search/books?q=title 1` (8,430 results) | 0.06 s | 3 s |
| `GET /search/books?author=...` | 0.03 s | 3 s |
| `GET /search/books?genre&areaId&minCondition` | 0.02 s | 3 s |
| `GET /search/books?page=700` (deep page) | 0.22 s | 3 s |
| `GET /matches` (first request builds the snapshot) | 0.87 s | 5 s |
| `GET /matches?page=2` (cached snapshot) | 0.20 s | 5 s |
| `GET /recommendations` | 0.10 s | 5 s |

A full job run on the same database recorded 20,021 swaps and notified all 40,042 participants once; writing the
rows took 67 s after the swaps were found; the whole run took under 3 minutes, inside the 300 s interval. On this data every reader's top 10 were direct swaps, because the many
genre-interest wishes create plenty of 2-way swaps and direct swaps get a bonus.

## 8. How to test

```bash
# Unit, service and in-memory performance tests (GoogleTest)
docker build backend -f backend/DockerFile --target build --build-arg WARNINGS_AS_ERRORS=ON

# Pages and API client (Vitest)
cd frontend && npm run check

# Real-database timings: start from an EMPTY local database
docker compose down -v && docker compose up -d --build
scripts/perf/run-perf.sh            # RUNS=10 for more samples
```

`run-perf.sh` registers `perf@example.com` and loads `scripts/perf/seed.sql`. Seed readers get the password hash
`!`, which no password verifies. Never run it against a shared database.

## 9. Not built yet (needs other modules)

- **Exchange module:** turning a suggestion into a proposal and reservation, and providing `ExchangeHistorySource`
  (books a reader received) for recommendations.
- **Notifications module:** a real `MatchNotifier` (in-app or e-mail) to replace `LoggingMatchNotifier`.
