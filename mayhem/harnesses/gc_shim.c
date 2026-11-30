/*
 * mayhem/harnesses/gc_shim.c — malloc-backed stand-in for the Boehm GC entry points pgcopydb uses.
 *
 * pgcopydb's defaults.h maps malloc/calloc/free/realloc/strdup/strndup onto GC_* (libgc), and the
 * code relies on the collector to reclaim what it does not free. Memory served by libgc's own heap
 * is invisible to AddressSanitizer, so a heap overflow in pgcopydb code would go unnoticed. The fuzz
 * harnesses link this file INSTEAD of -lgc: every pgcopydb allocation becomes an ordinary
 * ASan-tracked malloc, and is recorded so that fuzz_gc_collect_all() — called by each harness after
 * an input, when nothing allocated for it is reachable any more — frees it, as the collector would.
 * Allocations made inside fuzz_gc_permanent(1) ... fuzz_gc_permanent(0) are the exception: they
 * hold state the code keeps in static globals across calls, which a collector would keep alive.
 * This replaces only the allocator library; no pgcopydb code is changed. GC_malloc returns zeroed
 * memory, hence calloc.
 */
#include <stdlib.h>
#include <string.h>
#include <gc/gc.h>

#include "gc_shim.h"

typedef struct gc_hdr
{
	struct gc_hdr *prev;
	struct gc_hdr *next;
	int permanent;              /* never released by fuzz_gc_collect_all() */
} __attribute__((aligned(16))) gc_hdr;

static gc_hdr *gc_live = NULL;
static int gc_permanent_mode = 0;

void
fuzz_gc_permanent(int on)
{
	gc_permanent_mode = on;
}


static void *
gc_track_as(gc_hdr *h, int permanent)
{
	if (h == NULL)
	{
		return NULL;
	}
	h->permanent = permanent;
	if (permanent)
	{
		h->prev = h->next = NULL;
		return (void *) (h + 1);
	}
	h->prev = NULL;
	h->next = gc_live;
	if (gc_live != NULL)
	{
		gc_live->prev = h;
	}
	gc_live = h;
	return (void *) (h + 1);
}


static void *
gc_track(gc_hdr *h)
{
	return gc_track_as(h, gc_permanent_mode);
}


static gc_hdr *
gc_untrack(void *p)
{
	gc_hdr *h = ((gc_hdr *) p) - 1;

	if (h->permanent)
	{
		return h;
	}

	if (h->prev != NULL)
	{
		h->prev->next = h->next;
	}
	else
	{
		gc_live = h->next;
	}
	if (h->next != NULL)
	{
		h->next->prev = h->prev;
	}
	return h;
}


void *
GC_malloc(size_t n)
{
	return gc_track(calloc(1, sizeof(gc_hdr) + n));
}


void
GC_free(void *p)
{
	if (p != NULL)
	{
		free(gc_untrack(p));
	}
}


void *
GC_realloc(void *p, size_t n)
{
	if (p == NULL)
	{
		return GC_malloc(n);
	}
	gc_hdr *h = gc_untrack(p);
	int permanent = h->permanent;   /* a grown permanent block stays permanent */
	gc_hdr *nh = realloc(h, sizeof(gc_hdr) + n);

	if (nh == NULL)
	{
		gc_track_as(h, permanent);
		return NULL;
	}
	return gc_track_as(nh, permanent || gc_permanent_mode);
}


char *
GC_strdup(const char *s)
{
	if (s == NULL)
	{
		return NULL;
	}
	size_t n = strlen(s);
	char *d = GC_malloc(n + 1);

	if (d != NULL)
	{
		memcpy(d, s, n);
	}
	return d;
}


char *
GC_strndup(const char *s, size_t n)
{
	if (s == NULL)
	{
		return NULL;
	}
	size_t len = strnlen(s, n);
	char *d = GC_malloc(len + 1);

	if (d != NULL)
	{
		memcpy(d, s, len);
	}
	return d;
}


void
GC_gcollect(void)
{
}


void
fuzz_gc_collect_all(void)
{
	while (gc_live != NULL)
	{
		gc_hdr *h = gc_live;

		gc_live = h->next;
		free(h);
	}
}
