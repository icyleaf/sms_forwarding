#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/rules.h"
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

#define ASSERT_INT_EQ(expected, actual)                                                       \
    do {                                                                                      \
        int _e = (expected);                                                                  \
        int _a = (actual);                                                                    \
        if (_e != _a) {                                                                       \
            fprintf(stderr, "FAIL %s:%d: expected %d, got %d\n", __func__, __LINE__, _e, _a); \
            s_failures++;                                                                     \
            return;                                                                           \
        }                                                                                     \
    } while (0)

#define ASSERT_BOOL_EQ(expected, actual)                                                      \
    do {                                                                                      \
        bool _e = (expected);                                                                 \
        bool _a = (actual);                                                                   \
        if (_e != _a) {                                                                       \
            fprintf(stderr, "FAIL %s:%d: expected %s, got %s\n", __func__, __LINE__,          \
                    _e ? "true" : "false", _a ? "true" : "false");                            \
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

/* ---- 转发规则求值测试 ---- */

static bool mock_target_avail(int8_t target, void *ctx)
{
    const int *avail_ch = (const int *)ctx;
    if (target == RULE_TARGET_ALL) {
        return true;
    }
    if (target == RULE_TARGET_EMAIL) {
        return true;
    }
    return avail_ch && target == *avail_ch;
}

static void test_rules_empty_uses_fallback(void)
{
    forward_rule_t rules[FORWARD_RULE_MAX];
    memset(rules, 0, sizeof(rules));

    rule_decision_t d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                                       RULE_TARGET_EMAIL, 5, "10086", "你好", NULL, NULL);
    ASSERT_INT_EQ(-1, d.rule_index);
    ASSERT_INT_EQ(RULE_ACTION_FORWARD, d.action);
    ASSERT_INT_EQ(RULE_TARGET_EMAIL, d.target);
    ASSERT_BOOL_EQ(false, d.target_fell_back);
}

static void test_rules_blank_fields_never_match(void)
{
    forward_rule_t r = { .enabled = true, .action = RULE_ACTION_DROP, .target = RULE_TARGET_ALL };
    snprintf(r.sender, sizeof(r.sender), "   ");
    snprintf(r.text, sizeof(r.text), "\n\r  \n");
    ASSERT_BOOL_EQ(false, rules_match_one(&r, "10086", "任意短信"));
}

static void test_rules_sender_and_text_and_logic(void)
{
    forward_rule_t r = { .enabled = true, .action = RULE_ACTION_FORWARD, .target = 2 };
    snprintf(r.sender, sizeof(r.sender), "10086");
    snprintf(r.text, sizeof(r.text), "验证码\nOTP");

    /* 两者都满足（含 +86 规范化 + ASCII 忽略大小写 + 多行 OR） */
    ASSERT_BOOL_EQ(true, rules_match_one(&r, "+8610086", "您的 otp 为 8888"));
    ASSERT_BOOL_EQ(true, rules_match_one(&r, "1008611", "短信验证码 1234"));
    /* 只满足发送者不满足内容 */
    ASSERT_BOOL_EQ(false, rules_match_one(&r, "+8610086", "账单提醒"));
    /* 只满足内容不满足发送者 */
    ASSERT_BOOL_EQ(false, rules_match_one(&r, "95533", "短信验证码 1234"));

    /* 仅填写发送者单字段 */
    forward_rule_t sender_only = { .enabled = true, .action = RULE_ACTION_DROP, .target = RULE_TARGET_ALL };
    snprintf(sender_only.sender, sizeof(sender_only.sender), "95533");
    ASSERT_BOOL_EQ(true, rules_match_one(&sender_only, "+8695533", "任意内容"));
    ASSERT_BOOL_EQ(false, rules_match_one(&sender_only, "10086", "任意内容"));
}

static void test_rules_utf8_and_multiline_or(void)
{
    forward_rule_t r = { .enabled = true, .action = RULE_ACTION_DROP_LOG, .target = RULE_TARGET_ALL };
    snprintf(r.text, sizeof(r.text), "\n 退订 \r\n 广告\nPromo\n");

    ASSERT_BOOL_EQ(true, rules_match_one(&r, "106900", "回复TD退订短信"));
    ASSERT_BOOL_EQ(true, rules_match_one(&r, "106900", "限时 promo 活动"));
    ASSERT_BOOL_EQ(false, rules_match_one(&r, "106900", "您的快递已到达"));
}

static void test_rules_order_disabled_and_actions(void)
{
    forward_rule_t rules[FORWARD_RULE_MAX];
    memset(rules, 0, sizeof(rules));

    /* 规则 0：禁用，不应命中 */
    rules[0].enabled = false;
    rules[0].action = RULE_ACTION_DROP;
    snprintf(rules[0].text, sizeof(rules[0].text), "银行");

    /* 规则 1：启用，应首个命中 */
    rules[1].enabled = true;
    rules[1].action = RULE_ACTION_FORWARD;
    rules[1].target = 12; /* 兼容 1..50 动态通道 */
    snprintf(rules[1].name, sizeof(rules[1].name), "银行提醒");
    snprintf(rules[1].text, sizeof(rules[1].text), "银行");

    /* 规则 2：也匹配，但排在后面不生效 */
    rules[2].enabled = true;
    rules[2].action = RULE_ACTION_DROP_LOG;
    snprintf(rules[2].text, sizeof(rules[2].text), "银行");

    rule_decision_t d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                                       RULE_TARGET_ALL, 20, "95555", "招商银行消费提醒", NULL, NULL);
    ASSERT_INT_EQ(1, d.rule_index);
    ASSERT_INT_EQ(RULE_ACTION_FORWARD, d.action);
    ASSERT_INT_EQ(12, d.target);
    ASSERT_BOOL_EQ(false, d.target_fell_back);

    /* 规则 1 关闭后，规则 2 的 DROP_LOG 生效 */
    rules[1].enabled = false;
    d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                       RULE_TARGET_ALL, 20, "95555", "招商银行消费提醒", NULL, NULL);
    ASSERT_INT_EQ(2, d.rule_index);
    ASSERT_INT_EQ(RULE_ACTION_DROP_LOG, d.action);

    /* 规则 0 开启后，规则 0 的 DROP 首个命中生效 */
    rules[0].enabled = true;
    d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                       RULE_TARGET_ALL, 20, "95555", "招商银行消费提醒", NULL, NULL);
    ASSERT_INT_EQ(0, d.rule_index);
    ASSERT_INT_EQ(RULE_ACTION_DROP, d.action);
}

static void test_rules_target_out_of_range_and_unavailable_fallback(void)
{
    forward_rule_t rules[FORWARD_RULE_MAX];
    memset(rules, 0, sizeof(rules));

    rules[0].enabled = true;
    rules[0].action = RULE_ACTION_FORWARD;
    rules[0].target = 8; /* 超出 channel_count=5 */
    snprintf(rules[0].text, sizeof(rules[0].text), "告警");

    rule_decision_t d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                                       RULE_TARGET_ALL, 5, "10086", "系统告警", NULL, NULL);
    ASSERT_INT_EQ(0, d.rule_index);
    ASSERT_INT_EQ(RULE_ACTION_FORWARD, d.action);
    ASSERT_INT_EQ(RULE_TARGET_ALL, d.target);
    ASSERT_BOOL_EQ(true, d.target_fell_back);

    /* 在范围内但通道未启用/无效，经回调回落到 RULE_TARGET_ALL */
    rules[0].target = 3;
    int only_ch1 = 1;
    d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                       RULE_TARGET_ALL, 5, "10086", "系统告警", mock_target_avail, &only_ch1);
    ASSERT_INT_EQ(0, d.rule_index);
    ASSERT_INT_EQ(RULE_TARGET_ALL, d.target);
    ASSERT_BOOL_EQ(true, d.target_fell_back);

    /* 有效通道正常命中不回落 */
    rules[0].target = 1;
    d = rules_evaluate(rules, FORWARD_RULE_MAX, RULE_ACTION_FORWARD,
                       RULE_TARGET_ALL, 5, "10086", "系统告警", mock_target_avail, &only_ch1);
    ASSERT_INT_EQ(1, d.target);
    ASSERT_BOOL_EQ(false, d.target_fell_back);
}

int main(void)
{
    RUN_TEST(test_format_device_url_valid_ip);
    RUN_TEST(test_format_device_url_empty_or_unassigned);
    RUN_TEST(test_render_all_placeholders);
    RUN_TEST(test_render_empty_and_null_vars);
    RUN_TEST(test_render_json_escaping);
    RUN_TEST(test_render_unknown_placeholder_preserved);
    RUN_TEST(test_rules_empty_uses_fallback);
    RUN_TEST(test_rules_blank_fields_never_match);
    RUN_TEST(test_rules_sender_and_text_and_logic);
    RUN_TEST(test_rules_utf8_and_multiline_or);
    RUN_TEST(test_rules_order_disabled_and_actions);
    RUN_TEST(test_rules_target_out_of_range_and_unavailable_fallback);

    if (s_failures > 0) {
        fprintf(stderr, "%d/%d tests failed\n", s_failures, s_tests);
        return 1;
    }
    printf("All %d tests passed\n", s_tests);
    return 0;
}
