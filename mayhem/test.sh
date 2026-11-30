#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# pgcopydb's own suite (tests/*) needs live Postgres servers via docker compose, so the oracle here
# is a set of golden-output tests of the offline `pgcopydb list toc` command (pg_restore --list TOC
# parser + its table / JSON / --use-list writers) on upstream's own fixture
# tests/toc-coverage/expected-pg-restore-list.txt. The binary is the normal-flags build from
# mayhem/build.sh; the expected outputs in mayhem/test/ were produced by it at the integration commit.
PGCOPYDB="$SRC/mayhem/out/pgcopydb"
FIXTURE="$SRC/tests/toc-coverage/expected-pg-restore-list.txt"
EXP="$SRC/mayhem/test"
if [ ! -x "$PGCOPYDB" ]; then
  echo "FATAL: $PGCOPYDB missing — run mayhem/build.sh first" >&2
  emit_ctrf "pgcopydb-golden" 0 1 0
  exit 1
fi
WORK="$(mktemp -d "${TMPDIR:-/tmp}/pgcopydb-test.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
export TMPDIR="$WORK"

passed=0 failed=0
check() {  # check <name> <expected file> <actual file>
  if [ -s "$3" ] && diff -u "$2" "$3" > "$WORK/$1.diff"; then
    echo "PASS $1"; passed=$((passed + 1))
  else
    echo "FAIL $1"; head -20 "$WORK/$1.diff" 2>/dev/null; failed=$((failed + 1))
  fi
}

"$PGCOPYDB" list toc --json --restore-list "$FIXTURE" > "$WORK/toc.json" 2>"$WORK/err1" || true
check toc-json "$EXP/expected-toc.json" "$WORK/toc.json"

"$PGCOPYDB" list toc --restore-list "$FIXTURE" > "$WORK/toc.txt" 2>"$WORK/err2" || true
check toc-table "$EXP/expected-toc.txt" "$WORK/toc.txt"

"$PGCOPYDB" list toc --json --restore-list "$FIXTURE" --name "fixture*" --schema-name toc_fixture \
  > "$WORK/toc-name.json" 2>"$WORK/err3" || true
check toc-filtered-json "$EXP/expected-toc-name.json" "$WORK/toc-name.json"

"$PGCOPYDB" list toc --restore-list "$FIXTURE" --name "fixture*" --use-list "$WORK/ul.txt" \
  > /dev/null 2>"$WORK/err4" || true
check toc-use-list "$EXP/expected-ul.txt" "$WORK/ul.txt"

emit_ctrf "pgcopydb-golden" "$passed" "$failed" 0
