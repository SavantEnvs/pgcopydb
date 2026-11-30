/*
 * fuzz_toc — pg_restore --list TOC parser (flex/bison grammar in archive_toc_*.{l,y}).
 *
 * Mirrors `pgcopydb list toc --restore-list <file>` (cli_list.c:cli_list_toc): the file is handed
 * to archive_iter_toc(), which splits it into lines and runs each through archive_toc_parse_line();
 * the callback reads every parsed field the way the CLI's own hook does.
 *
 * State kept across inputs, on purpose: the flex scanner keeps its buffers in static globals from
 * one line, and one file, to the next (archive_toc_lexer.l: archive_toc_buffer, flex's buffer stack
 * and %option stack start-condition stack). Those are allocated as permanent (gc_shim.c) — once in
 * LLVMFuzzerInitialize with a warm-up line that pushes a start condition, and after each input by
 * archive_toc_lex_line(""), which is how the lexer itself releases the previous line's buffer — so
 * releasing an input's other allocations cannot leave the scanner pointing at freed memory. Every
 * input still starts the same way: archive_toc_lex_line() resets the start condition and nested
 * mode on each line.
 */
#include "postgres_fe.h"
#include "parson.h"
#include "defaults.h"
#include "pgcmd.h"
#include "fuzz_common.h"
#include "archive_toc_lexer.h"

static bool
toc_hook(void *ctx, ArchiveContentItem *item)
{
	size_t *sum = (size_t *) ctx;

	*sum += item->dumpId + item->catalogOid + item->objectOid + item->desc;
	*sum += strlen(item->nspname) + strlen(item->relname) + strlen(item->name) +
			strlen(item->owner);
	if (item->description != NULL)
	{
		*sum += strlen(item->description);
	}
	if (item->restoreListName != NULL)
	{
		*sum += strlen(item->restoreListName);
	}
	if (item->isCompositeTag && item->objectTypeText != NULL)
	{
		*sum += strlen(item->objectTypeText) + item->objectType;
	}
	return true;
}


int
LLVMFuzzerInitialize(int *argc, char ***argv)
{
	fuzz_quiet_logs();

	/* Warm-up: a line with a quoted identifier allocates the scanner's stacks, permanently. */
	static const char warm[] = "3588; 0 0 COMMENT s FUNCTION \"F n\"(a integer) postgres\n";
	char path[1024];

	fuzz_gc_permanent(1);
	if (fuzz_write_tmp((const uint8_t *) warm, sizeof(warm) - 1, path, sizeof(path)) == 0)
	{
		size_t sum = 0;

		(void) archive_iter_toc(path, &sum, toc_hook);
		unlink(path);
	}
	archive_toc_lex_line("");
	fuzz_gc_permanent(0);
	fuzz_gc_collect_all();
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

	size_t sum = 0;

	(void) archive_iter_toc(path, &sum, toc_hook);
	unlink(path);

	fuzz_gc_permanent(1);
	archive_toc_lex_line("");
	fuzz_gc_permanent(0);
	fuzz_gc_collect_all();
	return 0;
}
