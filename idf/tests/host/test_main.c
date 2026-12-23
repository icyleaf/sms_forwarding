#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/sbuf.h"
#include "notify/push_template.h"

static int s_failures = 0;
static int s_tests = 0;

#define ASSERT_STR_EQ(expected, actual)                                                       \
    do {                                                                                      \
        const char *_e = (expected);                                                          \
        const char *_a = (actual);                                                            \
        if (strcmp(_e, _a) != 0) {                                                            \
            fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\"\n", __func__, __LINE__,  \
                    _e, _a);                                                                  \
            s_failures++;                                                                     \
            return;                                                                           \
        }                                                                                     \
    } while (0)

#define RUN_TEST(fn)                                                                          \
    do {                                                                                      \
        s_tests++;                                                                            \
        int _before = s_failures;                                                             \
        fn();                                                                                 \
        if (s_failures == _before) {                                                          \
            printf("PASS %s\n", #fn);                                                         \
        }                                                                                     \
    } while (0)

static void test_format_device_url_valid_ip(void)
{
    char url[64];
    push_template_format_device_url(url, sizeof(url), "192.168.10.124");
    ASSERT_STR_EQ("http://192.168.10.124", url);
}

static void test_format_device_url_empty_or_unassigned(void)
{
    char url[64];
    push_template_format_device_url(url, sizeof(url), NULL);
    ASSERT_STR_EQ("", url);

    push_template_format_device_url(url, sizeof(url), "");
    ASSERT_STR_EQ("", url);

    push_template_format_device_url(url, sizeof(url), "0.0.0.0");
    ASSERT_STR_EQ("", url);
}

static void test_render_all_placeholders(void)
{
    sbuf_t out;
    sbuf_init(&out);
    push_template_vars_t vars = {
        .sender = "+8610086",
        .message = "验证码 123456",
        .timestamp = "26/12/23 16:00:00",
        .self_phone = "+8613800138000",
        .device_url = "http://192.168.10.124",
    };
    const char *tpl =
        "{\"from\":\"{sender}\",\"msg\":\"{message}\",\"ts\":\"{timestamp}\","
        "\"self\":\"{self_phone}\",\"phone\":\"{phone}\",\"url\":\"{deviceUrl}\"}";

    push_template_render(&out, tpl, &vars);
    ASSERT_STR_EQ(
        "{\"from\":\"+8610086\",\"msg\":\"验证码 123456\",\"ts\":\"26/12/23 16:00:00\","
        "\"self\":\"+8613800138000\",\"phone\":\"+8613800138000\","
        "\"url\":\"http://192.168.10.124\"}",
        sbuf_cstr(&out));
    sbuf_free(&out);
}

static void test_render_empty_and_null_vars(void)
{
    sbuf_t out;
    sbuf_init(&out);
    push_template_vars_t vars = {
        .sender = NULL,
        .message = "",
        .timestamp = NULL,
        .self_phone = "",
        .device_url = NULL,
    };
    const char *tpl =
        "{\"s\":\"{sender}\",\"m\":\"{message}\",\"t\":\"{timestamp}\","
        "\"p\":\"{phone}\",\"sp\":\"{self_phone}\",\"u\":\"{deviceUrl}\"}";

    push_template_render(&out, tpl, &vars);
    ASSERT_STR_EQ("{\"s\":\"\",\"m\":\"\",\"t\":\"\",\"p\":\"\",\"sp\":\"\",\"u\":\"\"}",
                  sbuf_cstr(&out));
    sbuf_free(&out);
}

static void test_render_json_escaping(void)
{
    sbuf_t out;
    sbuf_init(&out);
    push_template_vars_t vars = {
        .sender = "Bank \"VIP\"",
        .message = "Line1\nLine2\t\\path\\end",
        .timestamp = "26/12/23\r16:00",
        .self_phone = "\"138\\00\"",
        .device_url = "http://192.168.1.2/\"a\"",
    };
    const char *tpl =
        "{\"s\":\"{sender}\",\"m\":\"{message}\",\"t\":\"{timestamp}\","
        "\"p\":\"{phone}\",\"u\":\"{deviceUrl}\"}";

    push_template_render(&out, tpl, &vars);
    ASSERT_STR_EQ(
        "{\"s\":\"Bank \\\"VIP\\\"\",\"m\":\"Line1\\nLine2\\t\\\\path\\\\end\","
        "\"t\":\"26/12/23\\r16:00\",\"p\":\"\\\"138\\\\00\\\"\","
        "\"u\":\"http://192.168.1.2/\\\"a\\\"\"}",
        sbuf_cstr(&out));
    sbuf_free(&out);
}

static void test_render_unknown_placeholder_preserved(void)
{
    sbuf_t out;
    sbuf_init(&out);
    push_template_vars_t vars = {
        .sender = "10086",
        .message = "hi",
        .timestamp = "",
        .self_phone = "",
        .device_url = "",
    };
    push_template_render(&out, "{\"k\":\"{unknown}\",\"s\":\"{sender}\"}", &vars);
    ASSERT_STR_EQ("{\"k\":\"{unknown}\",\"s\":\"10086\"}", sbuf_cstr(&out));
    sbuf_free(&out);
}

int main(void)
{
    RUN_TEST(test_format_device_url_valid_ip);
    RUN_TEST(test_format_device_url_empty_or_unassigned);
    RUN_TEST(test_render_all_placeholders);
    RUN_TEST(test_render_empty_and_null_vars);
    RUN_TEST(test_render_json_escaping);
    RUN_TEST(test_render_unknown_placeholder_preserved);

    if (s_failures > 0) {
        fprintf(stderr, "%d/%d tests failed\n", s_failures, s_tests);
        return 1;
    }
    printf("All %d tests passed\n", s_tests);
    return 0;
}
