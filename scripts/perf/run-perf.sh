#!/usr/bin/env bash
# Times search and matching against a real backend and database.
#
# Targets (non-functional requirements):
#   search   GET /api/search/books        within 3 seconds
#   matching GET /api/matches             within 5 seconds
#
# Needs: bash, curl, and `docker compose up` on an EMPTY local database. It
# registers perf@example.com, loads scripts/perf/seed.sql (3,000 readers,
# 15,000 listings, about 24,000 wishes), then times each request RUNS times and
# reports the slowest. Never point it at a shared or production database.
#
#   scripts/perf/run-perf.sh                 # defaults
#   API_URL=http://127.0.0.1:8080/api RUNS=10 scripts/perf/run-perf.sh
set -u
B="${API_URL:-http://127.0.0.1:8080/api}"
RUNS="${RUNS:-5}"
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PSQL="${PSQL:-docker compose -f $ROOT/docker-compose.yml exec -T db sh -c 'psql -qtA -v ON_ERROR_STOP=1 -U \"\$POSTGRES_USER\" -d \"\$POSTGRES_DB\"'}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
J='Content-Type: application/json'
fails=0

status=$(curl -s -o /dev/null -w '%{http_code}' -c "$work/jar" -H "$J" \
  -d '{"email":"perf@example.com","password":"perf-password-123","displayName":"Perf Reader"}' "$B/auth/register")
if [ "$status" != 201 ]; then
  echo "Could not register perf@example.com (HTTP $status). Start from an empty database: docker compose down -v && docker compose up -d"
  exit 1
fi
echo "Loading seed data..."
eval "$PSQL" < "$ROOT/scripts/perf/seed.sql" || exit 1

# time NAME TARGET_SECONDS URL: prints the slowest of RUNS requests.
time_it() {
  local name=$1 target=$2 url=$3 slowest=0 t code
  for _ in $(seq "$RUNS"); do
    read -r code t < <(curl -s -o "$work/body" -w '%{http_code} %{time_total}\n' -b "$work/jar" --max-time 30 "$url")
    if [ "$code" != 200 ]; then echo "FAIL $name (HTTP $code)"; fails=$((fails+1)); return; fi
    slowest=$(awk -v a="$slowest" -v b="$t" 'BEGIN { print (b > a) ? b : a }')
  done
  if awk -v s="$slowest" -v t="$target" 'BEGIN { exit !(s < t) }'; then
    echo "PASS $name: slowest ${slowest}s of $RUNS (target ${target}s)"
  else
    echo "FAIL $name: slowest ${slowest}s of $RUNS (target ${target}s)"; fails=$((fails+1))
  fi
}

time_it "search, no filters"           3 "$B/search/books"
time_it "search, text q=title 1"       3 "$B/search/books?q=title%201"
time_it "search, author"               3 "$B/search/books?author=author%2042"
time_it "search, genre + area + cond"  3 "$B/search/books?genre=FANTASY&areaId=3&minCondition=GOOD"
time_it "search, last page"            3 "$B/search/books?page=700&pageSize=20"
time_it "matches (first, cold cache)"  5 "$B/matches"
time_it "matches, page 2"              5 "$B/matches?page=2"
time_it "recommendations"              5 "$B/recommendations"

[ "$fails" -eq 0 ] && echo "All timings within target." || echo "$fails timing check(s) failed."
exit "$fails"
