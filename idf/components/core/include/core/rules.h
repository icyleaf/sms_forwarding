/**
 * @file rules.h
 * @brief 短信转发规则数据模型与纯 C 求值引擎（无硬件/RTOS 依赖，可在宿主机单测）。
 *
 * 规则为有序列表，首个启用且命中的规则生效；两个匹配字段（发送者/内容）均为子串匹配
 * （ASCII 忽略大小写），同时填写时取 AND，内容字段按换行分隔多个关键字取 OR；
 * 两个字段均留空时永不命中，避免空规则吞掉全部短信。
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FORWARD_RULE_MAX 10
#define FORWARD_RULE_NAME_LEN 24
#define FORWARD_RULE_SENDER_LEN 32
#define FORWARD_RULE_TEXT_LEN 128

/** 转发规则命中后的动作。 */
typedef enum {
    RULE_ACTION_FORWARD = 0,  /* 转发到目标 */
    RULE_ACTION_DROP = 1,     /* 丢弃（日志只记一行摘要，不含短信内容） */
    RULE_ACTION_DROP_LOG = 2, /* 丢弃并记录（日志包含发送者与短信内容） */
} rule_action_t;

/** 规则目标编码：0..channel_count-1 为动态推送通道索引，负值为特殊目标。 */
#define RULE_TARGET_EMAIL (-1) /* 仅邮件通道 */
#define RULE_TARGET_ALL (-2)   /* 全部启用推送通道 + 邮件通道 */

typedef struct {
    bool enabled;
    uint8_t action;
    int8_t target;
    char name[FORWARD_RULE_NAME_LEN];
    char sender[FORWARD_RULE_SENDER_LEN];
    char text[FORWARD_RULE_TEXT_LEN];
} forward_rule_t;

typedef struct {
    int rule_index;        /* 0..FORWARD_RULE_MAX-1；-1 表示走兜底 */
    uint8_t action;        /* rule_action_t */
    int8_t target;         /* 最终生效目标（越界或不可用时已回落为 RULE_TARGET_ALL） */
    bool target_fell_back; /* 原目标越界或不可用而回落到全部时为 true */
} rule_decision_t;

typedef bool (*rule_target_avail_fn)(int8_t target, void *ctx);

/** 校验动作值合法性，非法时回退为 RULE_ACTION_FORWARD。 */
uint8_t rules_sanitize_action(uint8_t action);

/** 校验目标编码范围（相对当前 channel_count），越界时回退为 RULE_TARGET_ALL。 */
int8_t rules_sanitize_target(int8_t target, int channel_count);

/** 判断单条规则是否命中给定发送者与短信内容（忽略 rule->enabled）。 */
bool rules_match_one(const forward_rule_t *rule, const char *sender, const char *text);

/**
 * 按顺序对 rules[0..count-1] 求值，首个启用且命中的规则生效；无命中则走兜底。
 * 动作为转发时检查目标范围及 target_avail 回调（可为 NULL），不可用则回落到 RULE_TARGET_ALL。
 */
rule_decision_t rules_evaluate(const forward_rule_t *rules, int count, uint8_t fallback_action,
                               int8_t fallback_target, int channel_count, const char *sender,
                               const char *text, rule_target_avail_fn target_avail, void *ctx);

/** 动作中文标签（用于日志与规则测试输出）。 */
const char *rules_action_label(uint8_t action);
