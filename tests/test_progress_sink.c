/*
 * test_progress_sink.c — Tests for progress_sink.c (human-readable progress output).
 *
 * Covers:
 *   - cbm_progress_sink_init / fini lifecycle
 *   - cbm_progress_sink_fn dispatch for each event type
 *   - extract_kv (tested indirectly through event dispatch)
 *   - Edge cases: NULL input, unknown events, missing fields
 */
#include "test_framework.h"
#include "cli/progress_sink.h"
#include "foundation/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Capture output ─────────────────────────────────────────────── */

static char g_out_buf[8192];
static FILE *g_memfile;

static void capture_start(void) {
    g_out_buf[0] = '\0';
    g_memfile = fmemopen(g_out_buf, sizeof(g_out_buf), "w");
}

static void capture_stop(void) {
    if (g_memfile) {
        fflush(g_memfile);
        fclose(g_memfile);
        g_memfile = NULL;
    }
}

/* ── Tests ─────────────────────────────────────────────────────── */

TEST(progress_sink_init_fini_no_crash) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fini();
    capture_stop();
    PASS();
}

TEST(progress_sink_null_line) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn(NULL);
    cbm_progress_sink_fini();
    capture_stop();
    /* No output, no crash */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_empty_line) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("");
    cbm_progress_sink_fini();
    capture_stop();
    /* No msg= key → no output */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_unknown_event) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=unknown.event foo=bar");
    cbm_progress_sink_fini();
    capture_stop();
    /* Unknown msg → no progress output */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_discover_with_files) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.discover files=42");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "Discovering files"));
    ASSERT_NOT_NULL(strstr(g_out_buf, "42"));
    PASS();
}

TEST(progress_sink_discover_no_files) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.discover");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "Discovering files..."));
    PASS();
}

TEST(progress_sink_route_full) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.route path=full");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "Starting full index"));
    PASS();
}

TEST(progress_sink_route_incremental) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.route path=incremental");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "Starting incremental index"));
    PASS();
}

TEST(progress_sink_pass_start_structure) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.start pass=structure");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "[1/9] Building file structure"));
    PASS();
}

TEST(progress_sink_pass_start_other) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.start pass=parallel_extract");
    cbm_progress_sink_fini();
    capture_stop();
    /* Non-structure passes don't emit on pass.start */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_pass_timing_parallel_extract) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.timing pass=parallel_extract ms=100");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "[2/9] Extracting definitions"));
    PASS();
}

TEST(progress_sink_pass_timing_registry_build) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.timing pass=registry_build ms=50");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "[3/9] Building registry"));
    PASS();
}

TEST(progress_sink_pass_timing_dump) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.timing pass=dump ms=200");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "[9/9] Writing database"));
    PASS();
}

TEST(progress_sink_pass_timing_unknown_pass) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pass.timing pass=nonexistent ms=10");
    cbm_progress_sink_fini();
    capture_stop();
    /* Unknown pass name → no label output */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_done_simple) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.done elapsed_ms=1234");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "Done"));
    PASS();
}

TEST(progress_sink_done_with_gbuf) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    /* First set gbuf stats */
    cbm_progress_sink_fn("level=info msg=gbuf.dump nodes=100 edges=200");
    cbm_progress_sink_fn("level=info msg=pipeline.done elapsed_ms=500");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "100 nodes"));
    ASSERT_NOT_NULL(strstr(g_out_buf, "200 edges"));
    ASSERT_NOT_NULL(strstr(g_out_buf, "500 ms"));
    PASS();
}

TEST(progress_sink_extract_progress) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=parallel.extract.progress done=50 total=100");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "50/100"));
    ASSERT_NOT_NULL(strstr(g_out_buf, "50%"));
    PASS();
}

TEST(progress_sink_extract_progress_zero_total) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=parallel.extract.progress done=0 total=0");
    cbm_progress_sink_fini();
    capture_stop();
    ASSERT_NOT_NULL(strstr(g_out_buf, "0%"));
    PASS();
}

TEST(progress_sink_no_msg_key) {
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info phase=extract files=100");
    cbm_progress_sink_fini();
    capture_stop();
    /* No msg= key → silently ignored */
    ASSERT_STR_EQ(g_out_buf, "");
    PASS();
}

TEST(progress_sink_reinit) {
    /* Re-initializing should reset state */
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=gbuf.dump nodes=50 edges=75");
    cbm_progress_sink_fini();
    capture_stop();

    /* Re-init with fresh buffer */
    capture_start();
    cbm_progress_sink_init(g_memfile);
    cbm_progress_sink_fn("level=info msg=pipeline.done elapsed_ms=100");
    cbm_progress_sink_fini();
    capture_stop();

    /* gbuf stats should have been reset → "Done." without node/edge counts */
    ASSERT_NOT_NULL(strstr(g_out_buf, "Done"));
    ASSERT_NULL(strstr(g_out_buf, "50 nodes"));
    PASS();
}

/* ── Suite ─────────────────────────────────────────────────────── */

SUITE(progress_sink) {
    RUN_TEST(progress_sink_init_fini_no_crash);
    RUN_TEST(progress_sink_null_line);
    RUN_TEST(progress_sink_empty_line);
    RUN_TEST(progress_sink_unknown_event);
    RUN_TEST(progress_sink_discover_with_files);
    RUN_TEST(progress_sink_discover_no_files);
    RUN_TEST(progress_sink_route_full);
    RUN_TEST(progress_sink_route_incremental);
    RUN_TEST(progress_sink_pass_start_structure);
    RUN_TEST(progress_sink_pass_start_other);
    RUN_TEST(progress_sink_pass_timing_parallel_extract);
    RUN_TEST(progress_sink_pass_timing_registry_build);
    RUN_TEST(progress_sink_pass_timing_dump);
    RUN_TEST(progress_sink_pass_timing_unknown_pass);
    RUN_TEST(progress_sink_done_simple);
    RUN_TEST(progress_sink_done_with_gbuf);
    RUN_TEST(progress_sink_extract_progress);
    RUN_TEST(progress_sink_extract_progress_zero_total);
    RUN_TEST(progress_sink_no_msg_key);
    RUN_TEST(progress_sink_reinit);
}
