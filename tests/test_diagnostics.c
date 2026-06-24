/*
 * test_diagnostics.c — Tests for diagnostics.c (periodic diagnostics writer).
 *
 * Covers:
 *   - cbm_diag_record_query() atomic stats tracking
 *   - cbm_diag_start() / cbm_diag_stop() lifecycle
 *   - Query stats accumulation (count, errors, time, max)
 */
#include "test_framework.h"
#include "foundation/diagnostics.h"

#include <stdatomic.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

/* ── Tests: query stats recording ─────────────────────────────── */

TEST(diag_record_query_increments_count) {
    /* Reset global stats */
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(100, false);
    cbm_diag_record_query(200, false);
    cbm_diag_record_query(300, false);

    ASSERT_EQ(atomic_load(&g_query_stats.count), 3);
    PASS();
}

TEST(diag_record_query_tracks_errors) {
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(100, false);
    cbm_diag_record_query(200, true);
    cbm_diag_record_query(300, true);

    ASSERT_EQ(atomic_load(&g_query_stats.count), 3);
    ASSERT_EQ(atomic_load(&g_query_stats.errors), 2);
    PASS();
}

TEST(diag_record_query_accumulates_time) {
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(100, false);
    cbm_diag_record_query(200, false);
    cbm_diag_record_query(300, false);

    ASSERT_EQ(atomic_load(&g_query_stats.time_us), 600);
    PASS();
}

TEST(diag_record_query_tracks_max) {
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(100, false);
    cbm_diag_record_query(500, false);
    cbm_diag_record_query(200, false);

    ASSERT_EQ(atomic_load(&g_query_stats.max_us), 500);
    PASS();
}

TEST(diag_record_query_max_monotonic) {
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(1000, false);
    cbm_diag_record_query(500, false);
    cbm_diag_record_query(800, false);

    /* Max should stay at 1000 even when smaller values come after */
    ASSERT_EQ(atomic_load(&g_query_stats.max_us), 1000);
    PASS();
}

TEST(diag_record_query_zero_duration) {
    atomic_store(&g_query_stats.count, 0);
    atomic_store(&g_query_stats.errors, 0);
    atomic_store(&g_query_stats.time_us, 0);
    atomic_store(&g_query_stats.max_us, 0);

    cbm_diag_record_query(0, false);

    ASSERT_EQ(atomic_load(&g_query_stats.count), 1);
    ASSERT_EQ(atomic_load(&g_query_stats.time_us), 0);
    ASSERT_EQ(atomic_load(&g_query_stats.max_us), 0);
    PASS();
}

/* ── Tests: start/stop lifecycle ──────────────────────────────── */

TEST(diag_start_disabled_by_default) {
    /* Without CBM_DIAGNOSTICS set, start should return false */
    unsetenv("CBM_DIAGNOSTICS");
    bool started = cbm_diag_start();
    ASSERT_FALSE(started);
    PASS();
}

TEST(diag_start_disabled_by_empty) {
    setenv("CBM_DIAGNOSTICS", "", 1);
    bool started = cbm_diag_start();
    ASSERT_FALSE(started);
    unsetenv("CBM_DIAGNOSTICS");
    PASS();
}

TEST(diag_start_disabled_by_zero) {
    setenv("CBM_DIAGNOSTICS", "0", 1);
    bool started = cbm_diag_start();
    ASSERT_FALSE(started);
    unsetenv("CBM_DIAGNOSTICS");
    PASS();
}

TEST(diag_start_enabled_and_stop) {
    setenv("CBM_DIAGNOSTICS", "1", 1);
    bool started = cbm_diag_start();
    ASSERT_TRUE(started);
    /* Let it write at least once — a brief pause */
    usleep(50000); /* 50ms */
    cbm_diag_stop();
    unsetenv("CBM_DIAGNOSTICS");
    PASS();
}

TEST(diag_start_enabled_true_string) {
    setenv("CBM_DIAGNOSTICS", "true", 1);
    bool started = cbm_diag_start();
    ASSERT_TRUE(started);
    cbm_diag_stop();
    unsetenv("CBM_DIAGNOSTICS");
    PASS();
}

TEST(diag_stop_noop_when_not_started) {
    /* Should not crash when called without start */
    cbm_diag_stop();
    PASS();
}

TEST(diag_stop_idempotent) {
    setenv("CBM_DIAGNOSTICS", "1", 1);
    bool started = cbm_diag_start();
    ASSERT_TRUE(started);
    cbm_diag_stop();
    /* Second stop should be safe */
    cbm_diag_stop();
    unsetenv("CBM_DIAGNOSTICS");
    PASS();
}

/* ── Suite ─────────────────────────────────────────────────────── */

SUITE(diagnostics) {
    /* Query stats */
    RUN_TEST(diag_record_query_increments_count);
    RUN_TEST(diag_record_query_tracks_errors);
    RUN_TEST(diag_record_query_accumulates_time);
    RUN_TEST(diag_record_query_tracks_max);
    RUN_TEST(diag_record_query_max_monotonic);
    RUN_TEST(diag_record_query_zero_duration);
    /* Lifecycle */
    RUN_TEST(diag_start_disabled_by_default);
    RUN_TEST(diag_start_disabled_by_empty);
    RUN_TEST(diag_start_disabled_by_zero);
    RUN_TEST(diag_start_enabled_and_stop);
    RUN_TEST(diag_start_enabled_true_string);
    RUN_TEST(diag_stop_noop_when_not_started);
    RUN_TEST(diag_stop_idempotent);
}
