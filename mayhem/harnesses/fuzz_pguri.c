/*
 * fuzz_pguri — Postgres connection-string parsing and password scrubbing (parsing_utils.c).
 *
 * Mirrors cli_common.c:cli_prepare_pguris, which runs every --source/--target/--logrep value
 * through parse_and_scrub_connection_string() (libpq PQconninfoParse + pgcopydb's URI rebuild,
 * multi-host host/port lists, percent-escaping) before any connection is attempted, and
 * bareConnectionString() used for the logs.
 */
#include "postgres_fe.h"
#include "parson.h"
#include "defaults.h"
#include "parsing_utils.h"
#include "fuzz_common.h"

int
LLVMFuzzerInitialize(int *argc, char ***argv)
{
	fuzz_quiet_logs();
	return 0;
}


int
LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* A command-line argument is a NUL-terminated string: it cannot hold a NUL byte. */
	if (memchr(data, 0, size) != NULL)
	{
		return -1;
	}

	char *uri = calloc(1, size + 1);

	if (uri == NULL)
	{
		return 0;
	}
	memcpy(uri, data, size);

	SafeURI *safe = calloc(1, sizeof(SafeURI));
	SafeURI *bare = calloc(1, sizeof(SafeURI));

	if (safe != NULL && parse_and_scrub_connection_string(uri, safe) && safe->pguri != NULL)
	{
		(void) strlen(safe->pguri);
	}
	if (bare != NULL)
	{
		(void) bareConnectionString(uri, bare);
	}
	free(safe);
	free(bare);
	free(uri);
	fuzz_gc_collect_all();
	return 0;
}
