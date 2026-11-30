/* mayhem/harnesses/gc_shim.h — see gc_shim.c. */
#ifndef PGCOPYDB_FUZZ_GC_SHIM_H
#define PGCOPYDB_FUZZ_GC_SHIM_H
/* Free everything pgcopydb allocated through GC_* since the last call (end of one input). */
void fuzz_gc_collect_all(void);
/* While on, allocations are permanent (process-lifetime state kept in static globals). */
void fuzz_gc_permanent(int on);
#endif
