/*
 * test_profile.c — Tests for activatable profiling (src/foundation/profile.c).
 *
 * Covers:
 *   - cbm_profile_init() reads CBM_PROFILE env var
 *   - cbm_profile_enable() force-enables
 *   - cbm_profile_now() returns monotonic time
 *   - cbm_profile_log_elapsed() formats timing output
 */
#include "test_framework.h"
#include "foundation/profile.h"
#include "foundation/log.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ── Capture log output ─────────────────────────────────────────── */

static char g_log_buf[4096];
static int g_log_off;

static void test_profile_sink(const char *line) {
    if (!line) return;
    int rem = (int)sizeof(g_log_buf) - g_log_off - 1;
    if (rem <= 0) return;
    int n = snprintf(g_log_buf + g_log_off, (size_t)rem, "%s\n", line);
    if (n > 0) g_log_off += n;
}

static void log_capture_start(void) {
    g_log_buf[0] = '\0';
    g_log_off = 0;
    cbm_log_set_sink(test_profile_sink);
}

static void log_capture_stop(void) {
    cbm_log_set_sink(NULL);
}

/* ── Tests ─────────────────────────────────────────────────────── */

TEST(profile_init_disabled_by_default) {
    /* Ensure CBM_PROFILE is unset */
    unsetenv("CBM_PROFILE");
    cbm_profile_active = false;
    cbm_profile_init();
    ASSERT_FALSE(cbm_profile_active);
    PASS();
}

TEST(profile_init_enabled_by_env) {
    setenv("CBM_PROFILE", "1", 1);
    cbm_profile_active = false;
    cbm_profile_init();
    ASSERT_TRUE(cbm_profile_active);
    /* Cleanup */
    unsetenv("CBM_PROFILE");
    cbm_profile_active = false;
    PASS();
}

TEST(profile_init_disabled_by_zero) {
    setenv("CBM_PROFILE", "0", 1);
    cbm_profile_active = false;
    cbm_profile_init();
    ASSERT_FALSE(cbm_profile_active);
    unsetenv("CBM_PROFILE");
    PASS();
}

TEST(profile_init_enabled_nonempty) {
    setenv("CBM_PROFILE", "yes", 1);
    cbm_profile_active = false;
    cbm_profile_init();
    ASSERT_TRUE(cbm_profile_active);
    unsetenv("CBM_PROFILE");
    cbm_profile_active = false;
    PASS();
}

TEST(profile_enable_forces_active) {
    cbm_profile_active = false;
    cbm_profile_enable();
    ASSERT_TRUE(cbm_profile_active);
    cbm_profile_active = false;
    PASS();
}

TEST(profile_now_returns_monotonic) {
    struct timespec ts1, ts2;
    cbm_profile_now(&ts1);
    usleep(100);
    cbm_profile_now(&ts2);

    /* ts2 must be >= ts1 */
    ASSERT_TRUE(ts2.tv_sec > ts1.tv_sec ||
                (ts2.tv_sec == ts1.tv_sec && ts2.tv_nsec >= ts1.tv_nsec));
    PASS();
}

TEST(profile_log_elapsed_basic) {
    cbm_profile_active = true;
    log_capture_start();

    struct timespec start;
    cbm_profile_now(&start);
    usleep(1000); /* 1ms delay */

    cbm_profile_log_elapsed("test_phase", "sub1", &start, 0);

    log_capture_stop();
    cbm_profile_active = false;

    /* Should contain phase and sub fields */
    ASSERT_NOT_NULL(strstr(g_log_buf, "prof"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "test_phase"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "sub1"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "ms="));
    ASSERT_NOT_NULL(strstr(g_log_buf, "us="));
    PASS();
}

TEST(profile_log_elapsed_with_items) {
    cbm_profile_active = true;
    log_capture_start();

    struct timespec start;
    cbm_profile_now(&start);
    usleep(1000); /* 1ms delay */

    cbm_profile_log_elapsed("extract", "files", &start, 42);

    log_capture_stop();
    cbm_profile_active = false;

    ASSERT_NOT_NULL(strstr(g_log_buf, "items=42"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "rate_per_s="));
    PASS();
}

TEST(profile_log_elapsed_items_zero_us) {
    /* If elapsed is ~0, rate calculation should not divide by zero */
    cbm_profile_active = true;
    log_capture_start();

    struct timespec start;
    cbm_profile_now(&start);
    /* Log immediately — near zero elapsed */
    cbm_profile_log_elapsed("fast", "instant", &start, 10);

    log_capture_stop();
    cbm_profile_active = false;

    /* Should not crash — output should contain the phase */
    ASSERT_NOT_NULL(strstr(g_log_buf, "fast"));
    PASS();
}

TEST(profile_macros_noop_when_inactive) {
    cbm_profile_active = false;
    log_capture_start();

    CBM_PROF_START(timer);
    CBM_PROF_END("noop", "test", timer);

    log_capture_stop();

    /* Nothing should be logged */
    ASSERT_EQ(g_log_off, 0);
    PASS();
}

TEST(profile_macros_emit_when_active) {
    cbm_profile_active = true;
    log_capture_start();

    CBM_PROF_START(timer);
    usleep(500);
    CBM_PROF_END("macro", "check", timer);

    log_capture_stop();
    cbm_profile_active = false;

    ASSERT_NOT_NULL(strstr(g_log_buf, "macro"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "check"));
    PASS();
}

TEST(profile_macros_end_n) {
    cbm_profile_active = true;
    log_capture_start();

    CBM_PROF_START(timer);
    usleep(1000);
    CBM_PROF_END_N("batch", "process", timer, 100);

    log_capture_stop();
    cbm_profile_active = false;

    ASSERT_NOT_NULL(strstr(g_log_buf, "batch"));
    ASSERT_NOT_NULL(strstr(g_log_buf, "items=100"));
    PASS();
}

/* ── Suite ─────────────────────────────────────────────────────── */

SUITE(profile) {
    RUN_TEST(profile_init_disabled_by_default);
    RUN_TEST(profile_init_enabled_by_env);
    RUN_TEST(profile_init_disabled_by_zero);
    RUN_TEST(profile_init_enabled_nonempty);
    RUN_TEST(profile_enable_forces_active);
    RUN_TEST(profile_now_returns_monotonic);
    RUN_TEST(profile_log_elapsed_basic);
    RUN_TEST(profile_log_elapsed_with_items);
    RUN_TEST(profile_log_elapsed_items_zero_us);
    RUN_TEST(profile_macros_noop_when_inactive);
    RUN_TEST(profile_macros_emit_when_active);
    RUN_TEST(profile_macros_end_n);
}
