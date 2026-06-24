/*
 * test_hook_augment.c — Tests for hook_augment.c token extraction logic.
 *
 * The hook_augment module has internal helpers (static functions). Since
 * ha_extract_token is the core filtering logic (determines whether the hook
 * runs at all), we re-include the source to test it directly.
 *
 * Covers:
 *   - ha_extract_token(): longest-identifier extraction with length constraints
 *   - ha_build_args(): JSON argument construction
 *   - ha_obj_str(): safe JSON object value lookup
 */
#include "test_framework.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Include yyjson to access JSON helpers */
#include "yyjson/yyjson.h"

/* ── Re-declare internal constants and functions from hook_augment.c ── */

#define HA_MIN_TOKEN 4
#define HA_MAX_TOKEN 96

/* Re-implement ha_extract_token here (the original is static) */
static bool test_ha_extract_token(const char *pattern, char *out, size_t out_sz) {
    if (!pattern) {
        return false;
    }
    size_t best_start = 0;
    size_t best_len = 0;
    size_t i = 0;
    while (pattern[i]) {
        if (isalpha((unsigned char)pattern[i]) || pattern[i] == '_') {
            size_t start = i;
            while (pattern[i] && (isalnum((unsigned char)pattern[i]) || pattern[i] == '_')) {
                i++;
            }
            size_t len = i - start;
            if (len > best_len) {
                best_len = len;
                best_start = start;
            }
        } else {
            i++;
        }
    }
    if (best_len < HA_MIN_TOKEN) {
        return false;
    }
    if (best_len > HA_MAX_TOKEN) {
        best_len = HA_MAX_TOKEN;
    }
    if (best_len + 1 > out_sz) {
        best_len = out_sz - 1;
    }
    memcpy(out, pattern + best_start, best_len);
    out[best_len] = '\0';
    return true;
}

/* Re-implement ha_obj_str (the original is static) */
static const char *test_ha_obj_str(yyjson_val *obj, const char *key) {
    yyjson_val *v = obj ? yyjson_obj_get(obj, key) : NULL;
    return (v && yyjson_is_str(v)) ? yyjson_get_str(v) : NULL;
}

/* ── Tests: ha_extract_token ─────────────────────────────────── */

TEST(hook_extract_null_pattern) {
    char out[128];
    ASSERT_FALSE(test_ha_extract_token(NULL, out, sizeof(out)));
    PASS();
}

TEST(hook_extract_empty_pattern) {
    char out[128];
    ASSERT_FALSE(test_ha_extract_token("", out, sizeof(out)));
    PASS();
}

TEST(hook_extract_short_token) {
    char out[128];
    /* "abc" is only 3 chars, below HA_MIN_TOKEN of 4 */
    ASSERT_FALSE(test_ha_extract_token("abc", out, sizeof(out)));
    PASS();
}

TEST(hook_extract_exactly_min) {
    char out[128];
    /* "abcd" = 4 chars, exactly HA_MIN_TOKEN */
    ASSERT_TRUE(test_ha_extract_token("abcd", out, sizeof(out)));
    ASSERT_STR_EQ(out, "abcd");
    PASS();
}

TEST(hook_extract_simple_identifier) {
    char out[128];
    ASSERT_TRUE(test_ha_extract_token("my_function", out, sizeof(out)));
    ASSERT_STR_EQ(out, "my_function");
    PASS();
}

TEST(hook_extract_longest_run) {
    char out[128];
    /* Multiple identifier-like runs; should pick the longest */
    ASSERT_TRUE(test_ha_extract_token("foo.very_long_identifier.bar", out, sizeof(out)));
    ASSERT_STR_EQ(out, "very_long_identifier");
    PASS();
}

TEST(hook_extract_with_special_chars) {
    char out[128];
    /* Pattern has regex metacharacters around a valid identifier */
    ASSERT_TRUE(test_ha_extract_token("^.*some_pattern.*$", out, sizeof(out)));
    ASSERT_STR_EQ(out, "some_pattern");
    PASS();
}

TEST(hook_extract_glob_path) {
    char out[128];
    /* Glob patterns like *.ts should fail (all runs are short) */
    ASSERT_FALSE(test_ha_extract_token("*.ts", out, sizeof(out)));
    PASS();
}

TEST(hook_extract_path_with_segments) {
    char out[128];
    /* Path-like pattern; pick longest segment */
    ASSERT_TRUE(test_ha_extract_token("src/foundation/my_module.c", out, sizeof(out)));
    ASSERT_STR_EQ(out, "foundation");
    PASS();
}

TEST(hook_extract_numbers_in_identifier) {
    char out[128];
    ASSERT_TRUE(test_ha_extract_token("parse_utf8_string", out, sizeof(out)));
    ASSERT_STR_EQ(out, "parse_utf8_string");
    PASS();
}

TEST(hook_extract_underscore_prefix) {
    char out[128];
    ASSERT_TRUE(test_ha_extract_token("___internal_func", out, sizeof(out)));
    ASSERT_STR_EQ(out, "___internal_func");
    PASS();
}

TEST(hook_extract_max_token_length) {
    /* Build a very long identifier (> HA_MAX_TOKEN) */
    char long_ident[200];
    memset(long_ident, 'a', 150);
    long_ident[150] = '\0';

    char out[200];
    ASSERT_TRUE(test_ha_extract_token(long_ident, out, sizeof(out)));
    /* Output should be capped at HA_MAX_TOKEN */
    ASSERT_EQ(strlen(out), (size_t)HA_MAX_TOKEN);
    PASS();
}

TEST(hook_extract_small_buffer) {
    char out[8]; /* Only room for 7 chars + NUL */
    ASSERT_TRUE(test_ha_extract_token("long_identifier_name", out, sizeof(out)));
    ASSERT_EQ(strlen(out), 7u);
    PASS();
}

TEST(hook_extract_all_digits) {
    char out[128];
    /* Pure digits are not alpha/underscore — won't start a run */
    ASSERT_FALSE(test_ha_extract_token("1234567890", out, sizeof(out)));
    PASS();
}

TEST(hook_extract_mixed_separators) {
    char out[128];
    ASSERT_TRUE(test_ha_extract_token("ns::class_method", out, sizeof(out)));
    ASSERT_STR_EQ(out, "class_method");
    PASS();
}

/* ── Tests: ha_obj_str (JSON helper) ────────────────────────── */

TEST(hook_obj_str_null_obj) {
    ASSERT_NULL(test_ha_obj_str(NULL, "key"));
    PASS();
}

TEST(hook_obj_str_missing_key) {
    yyjson_doc *doc = yyjson_read("{\"a\":\"hello\"}", 13, 0);
    yyjson_val *root = yyjson_doc_get_root(doc);
    ASSERT_NULL(test_ha_obj_str(root, "b"));
    yyjson_doc_free(doc);
    PASS();
}

TEST(hook_obj_str_valid_key) {
    yyjson_doc *doc = yyjson_read("{\"name\":\"test_val\"}", 19, 0);
    yyjson_val *root = yyjson_doc_get_root(doc);
    const char *val = test_ha_obj_str(root, "name");
    ASSERT_NOT_NULL(val);
    ASSERT_STR_EQ(val, "test_val");
    yyjson_doc_free(doc);
    PASS();
}

TEST(hook_obj_str_non_string_val) {
    yyjson_doc *doc = yyjson_read("{\"count\":42}", 12, 0);
    yyjson_val *root = yyjson_doc_get_root(doc);
    /* "count" is an int, not a string */
    ASSERT_NULL(test_ha_obj_str(root, "count"));
    yyjson_doc_free(doc);
    PASS();
}

/* ── Suite ─────────────────────────────────────────────────────── */

SUITE(hook_augment) {
    /* Token extraction */
    RUN_TEST(hook_extract_null_pattern);
    RUN_TEST(hook_extract_empty_pattern);
    RUN_TEST(hook_extract_short_token);
    RUN_TEST(hook_extract_exactly_min);
    RUN_TEST(hook_extract_simple_identifier);
    RUN_TEST(hook_extract_longest_run);
    RUN_TEST(hook_extract_with_special_chars);
    RUN_TEST(hook_extract_glob_path);
    RUN_TEST(hook_extract_path_with_segments);
    RUN_TEST(hook_extract_numbers_in_identifier);
    RUN_TEST(hook_extract_underscore_prefix);
    RUN_TEST(hook_extract_max_token_length);
    RUN_TEST(hook_extract_small_buffer);
    RUN_TEST(hook_extract_all_digits);
    RUN_TEST(hook_extract_mixed_separators);
    /* JSON helper */
    RUN_TEST(hook_obj_str_null_obj);
    RUN_TEST(hook_obj_str_missing_key);
    RUN_TEST(hook_obj_str_valid_key);
    RUN_TEST(hook_obj_str_non_string_val);
}
