/* mayhem/harnesses/fuzz_common.h — shared helpers for the pgcopydb harnesses. */
#ifndef PGCOPYDB_FUZZ_COMMON_H
#define PGCOPYDB_FUZZ_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "log.h"
#include "gc_shim.h"

/* Quiet pgcopydb's logger once: a constant, process-wide setting no input can change. */
static void
fuzz_quiet_logs(void)
{
	log_set_level(LOG_FATAL + 1);
	log_set_quiet(1);
}


/*
 * Write the input to a fresh file under $TMPDIR (pgcopydb's parsers read from a file name, as
 * the CLI options --restore-list / --filter do). Returns the path in buf, or -1.
 */
static int
fuzz_write_tmp(const uint8_t *data, size_t size, char *buf, size_t bufsize)
{
	const char *tmp = getenv("TMPDIR");

	if (tmp == NULL || *tmp == '\0')
	{
		tmp = "/tmp";
	}
	snprintf(buf, bufsize, "%s/pgcopydb-fuzz-XXXXXX", tmp);

	int fd = mkstemp(buf);

	if (fd < 0)
	{
		return -1;
	}

	size_t off = 0;

	while (off < size)
	{
		ssize_t w = write(fd, data + off, size - off);

		if (w <= 0)
		{
			close(fd);
			unlink(buf);
			return -1;
		}
		off += (size_t) w;
	}
	close(fd);
	return 0;
}

#endif
