#include "core/rules.h"

#include <ctype.h>
#include <string.h>

static inline char ascii_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool is_space_byte(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* 去首尾空白与 +86 前缀，返回 [begin, len) 切片 */
static void normalize_phone_slice(const char *s, const char **begin_out, size_t *len_out)
{
    if (!s) {
        *begin_out = "";
        *len_out = 0;
        return;
    }
    const char *start = s;
    while (*start && is_space_byte(*start)) {
        start++;
    }
    const char *end = start + strlen(start);
    while (end > start && is_space_byte(end[-1])) {
        end--;
    }
    if ((size_t)(end - start) >= 3 && start[0] == '+' && start[1] == '8' && start[2] == '6') {
        start += 3;
    }
    *begin_out = start;
    *len_out = (size_t)(end - start);
}

/* 子串匹配（ASCII 忽略大小写，UTF-8 多字节按字节精确比对） */
static bool contains_ci_slice(const char *hay, size_t hay_len, const char *needle,
                              size_t needle_len)
{
    if (needle_len == 0) {
        return true;
    }
    if (needle_len > hay_len) {
        return false;
    }
    for (size_t i = 0; i + needle_len <= hay_len; i++) {
        size_t j = 0;
        while (j < needle_len && ascii_lower(hay[i + j]) == ascii_lower(needle[j])) {
            j++;
        }
        if (j == needle_len) {
            return true;
        }
    }
    return false;
}

uint8_t rules_sanitize_action(uint8_t action)
{
    if (action == RULE_ACTION_DROP || action == RULE_ACTION_DROP_LOG) {
        return action;
    }
    return RULE_ACTION_FORWARD;
}

int8_t rules_sanitize_target(int8_t target, int channel_count)
{
    if (target == RULE_TARGET_ALL || target == RULE_TARGET_EMAIL) {
        return target;
    }
    if (target >= 0 && target < channel_count) {
        return target;
    }
    return RULE_TARGET_ALL;
}

bool rules_match_one(const forward_rule_t *rule, const char *sender, const char *text)
{
    if (!rule) {
        return false;
    }

    const char *sender_key = NULL;
    size_t sender_key_len = 0;
    normalize_phone_slice(rule->sender, &sender_key, &sender_key_len);

    /* 检查内容匹配字段是否至少含一个非空关键字行 */
    bool has_text_kw = false;
    bool text_matched = false;
    const char *text_str = text ? text : "";
    size_t text_len = strlen(text_str);

    const char *p = rule->text;
    while (*p) {
        const char *line_start = p;
        while (*p && *p != '\n' && *p != '\r') {
            p++;
        }
        const char *line_end = p;
        while (*p == '\n' || *p == '\r') {
            p++;
        }
        while (line_start < line_end && is_space_byte(*line_start)) {
            line_start++;
        }
        while (line_end > line_start && is_space_byte(line_end[-1])) {
            line_end--;
        }
        if (line_end > line_start) {
            has_text_kw = true;
            if (!text_matched &&
                contains_ci_slice(text_str, text_len, line_start, (size_t)(line_end - line_start))) {
                text_matched = true;
            }
        }
    }

    /* 两个匹配字段都留空时永不命中，避免空规则吞掉全部短信 */
    if (sender_key_len == 0 && !has_text_kw) {
        return false;
    }

    if (sender_key_len > 0) {
        const char *norm_sender = NULL;
        size_t norm_sender_len = 0;
        normalize_phone_slice(sender, &norm_sender, &norm_sender_len);
        if (!contains_ci_slice(norm_sender, norm_sender_len, sender_key, sender_key_len)) {
            return false;
        }
    }

    if (has_text_kw && !text_matched) {
        return false;
    }

    return true;
}

rule_decision_t rules_evaluate(const forward_rule_t *rules, int count, uint8_t fallback_action,
                               int8_t fallback_target, int channel_count, const char *sender,
                               const char *text, rule_target_avail_fn target_avail, void *ctx)
{
    rule_decision_t d = {
        .rule_index = -1,
        .action = rules_sanitize_action(fallback_action),
        .target = fallback_target,
        .target_fell_back = false,
    };

    if (rules && count > 0) {
        for (int i = 0; i < count; i++) {
            if (!rules[i].enabled) {
                continue;
            }
            if (!rules_match_one(&rules[i], sender, text)) {
                continue;
            }
            d.rule_index = i;
            d.action = rules_sanitize_action(rules[i].action);
            d.target = rules[i].target;
            break;
        }
    }

    if (d.action == RULE_ACTION_FORWARD) {
        bool in_range = (d.target == RULE_TARGET_ALL || d.target == RULE_TARGET_EMAIL ||
                         (d.target >= 0 && d.target < channel_count));
        bool available = in_range && (!target_avail || target_avail(d.target, ctx));
        if (!available) {
            d.target = RULE_TARGET_ALL;
            d.target_fell_back = true;
        }
    }

    return d;
}

const char *rules_action_label(uint8_t action)
{
    switch (action) {
    case RULE_ACTION_DROP:
        return "丢弃";
    case RULE_ACTION_DROP_LOG:
        return "丢弃并记录";
    default:
        return "转发";
    }
}
