#!/usr/bin/env bash
#
# mayhem/build.sh — build pgcopydb's fuzz harnesses (sanitized) and the oracle binary (normal flags).
#
# pgcopydb has no library: it is one CLI binary built by GNU make from src/bin/pgcopydb (+ vendored
# sqlite/parson/log/... in src/bin/lib). We build it twice in the same tree:
#   1) normal flags  -> mayhem/out/pgcopydb        (what mayhem/test.sh runs)
#   2) $SANITIZER_FLAGS + SanCov + $DEBUG_FLAGS     -> the objects the harnesses link
# Each harness links every pgcopydb object (main.o with main() renamed: libFuzzer provides main), against
# mayhem/harnesses/gc_shim.c instead of -lgc so pgcopydb's allocations stay visible to ASan.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
# GIT-VERSION-GEN runs `git describe`; the tree may be owned by another uid at re-run time.
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0="$SRC"

OUT="$SRC/mayhem/out"
PGDIR="$SRC/src/bin/pgcopydb"
SQLITE_O="$SRC/src/bin/lib/sqlite/sqlite3.o"
mkdir -p "$OUT"

clean_tree() {
  make -C "$SRC" clean >/dev/null
  rm -f "$SQLITE_O"
}

# 1) Oracle build: upstream's own flags (CC=clang by name), for mayhem/test.sh.
clean_tree
make -C "$SRC" -j"$MAYHEM_JOBS" bin CC="$CC" CFLAGS="$COVERAGE_FLAGS" LDFLAGS="$COVERAGE_FLAGS"
cp "$PGDIR/pgcopydb" "$OUT/pgcopydb"

# 2) Sanitized + coverage-instrumented build of the whole project.
FUZZ_CFLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS"
clean_tree
make -C "$SRC" -j"$MAYHEM_JOBS" bin CC="$CC" CFLAGS="$FUZZ_CFLAGS"

OBJS=()
for o in "$PGDIR"/*.o; do
  [ "$(basename "$o")" = main.o ] && continue
  OBJS+=("$o")
done
# main.o also holds the process-wide globals (pgcopydb_argv0, ps_buffer, log_semaphore, ...) the
# other objects reference; keep it, with its main() renamed so libFuzzer's / the standalone driver's wins.
objcopy --redefine-sym main=pgcopydb_main "$PGDIR/main.o" "$OUT/pgcopydb_main.o"
OBJS+=("$OUT/pgcopydb_main.o")

INC=(-I"$(pg_config --includedir)" -I"$(pg_config --includedir-server)"
     -I"$(pg_config --pkgincludedir)/internal" -I"$PGDIR")
for d in pg log/src subcommands.c libs parson uthash jenkins sqlite; do
  INC+=(-I"$SRC/src/bin/lib/$d")
done
# Same libraries the upstream Makefile links, minus -lgc (replaced by gc_shim.c).
LIBS=(-L"$(pg_config --pkglibdir)" -L"$(pg_config --libdir)" $(pg_config --libs)
      -lpq -lncurses -lpgcommon -lpgport -lm)

H="$SRC/mayhem/harnesses"
$CC $FUZZ_CFLAGS -c "$H/gc_shim.c" -o "$OUT/gc_shim.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

for h in fuzz_toc fuzz_filters fuzz_pguri fuzz_transform; do
  $CC -std=gnu99 -D_GNU_SOURCE $FUZZ_CFLAGS "${INC[@]}" -I"$H" -c "$H/$h.c" -o "$OUT/$h.o"
  $CC $FUZZ_CFLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "${OBJS[@]}" "$OUT/gc_shim.o" "$OUT/lsan_off.o" \
      "${LIBS[@]}" -o "$OUT/$h"
  $CC $FUZZ_CFLAGS "$OUT/$h.o" "$OUT/standalone_main.o" "${OBJS[@]}" "$OUT/gc_shim.o" "$OUT/lsan_off.o" \
      "${LIBS[@]}" -o "$OUT/$h-standalone"
done
ls -la "$OUT"
