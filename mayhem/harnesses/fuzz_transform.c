/*
 * fuzz_transform — logical-decoding JSON -> SQL transform (ld_transform.c, ld_wal2json.c,
 * ld_test_decoding.c, parson).
 *
 * Calls stream_transform_file(), the exported entry point behind the former offline
 * `pgcopydb stream transform <json> <sql>` command: it reads a JSON-lines file of decoded
 * messages (as pgcopydb's receiver stores them), parses each message and writes the SQL file
 * that `stream apply` replays. The first input byte selects the output plugin whose message
 * format is parsed (test_decoding or wal2json, the two the transform understands as JSON);
 * the rest is the JSON-lines file. No database is involved: the StreamSpecs is zeroed, as for the
 * former CLI command, which had no catalogs or target connection either.
 */
#include "postgres_fe.h"
#include "parson.h"
#include "defaults.h"
#include "ld_stream.h"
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
	if (size < 1)
	{
		return -1;
	}

	StreamOutputPlugin plugin =
		(data[0] & 1) ? STREAM_PLUGIN_TEST_DECODING : STREAM_PLUGIN_WAL2JSON;

	char json[1024];

	if (fuzz_write_tmp(data + 1, size - 1, json, sizeof(json)) != 0)
	{
		return 0;
	}

	char sql[1100];

	snprintf(sql, sizeof(sql), "%s.sql", json);

	StreamSpecs *specs = calloc(1, sizeof(StreamSpecs));

	if (specs != NULL)
	{
		specs->private.plugin = plugin;
		specs->slot.plugin = plugin;
		(void) stream_transform_file(specs, json, sql);
		if (specs->private.sqlFile != NULL)
		{
			fclose(specs->private.sqlFile);
		}
		free(specs);
	}

	char partial[1200];

	snprintf(partial, sizeof(partial), "%s.partial", sql);
	unlink(partial);
	unlink(sql);
	unlink(json);
	fuzz_gc_collect_all();
	return 0;
}
