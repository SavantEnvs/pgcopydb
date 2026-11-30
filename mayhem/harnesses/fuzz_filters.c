/*
 * fuzz_filters — the --filter / --filters INI file parser (filtering.c:parse_filters, vendored ini.h).
 *
 * Mirrors what every pgcopydb command given `--filter <file>` does before it connects anywhere
 * (cli_common.c: parse_filters(filterFileName, &filters)).
 */
#include "postgres_fe.h"
#include "parson.h"
#include "defaults.h"
#include "filtering.h"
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
	char path[1024];

	if (fuzz_write_tmp(data, size, path, sizeof(path)) != 0)
	{
		return 0;
	}

	SourceFilters *filters = calloc(1, sizeof(SourceFilters));

	if (filters != NULL)
	{
		(void) parse_filters(path, filters);
		free(filters);
	}
	unlink(path);
	fuzz_gc_collect_all();
	return 0;
}
