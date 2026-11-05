#ifndef RULES_H
#define RULES_H

#include "globals.h"

// 规则判定结果：target 已解析完成，不可用时已回落到 RULE_TARGET_ALL
struct RuleDecision {
  int ruleIndex;        // 命中的规则下标，-1 表示走兜底
  RuleAction action;    // 最终动作
  int8_t target;        // 最终目标（仅 FORWARD 有意义）
  bool targetFellBack;  // 目标通道不可用，已回落到全部启用通道
};

// 去除 +86 前缀，用于号码比较
String normalizePhone(const String& number);
// 子串匹配，ASCII 忽略大小写（UTF-8 多字节按字节比较）
bool containsIgnoreCase(const String& haystack, const String& needle);
// 单条规则是否命中（两个字段都为空时永不命中，避免误吞全部短信）
bool ruleMatches(const ForwardRule& rule, const String& sender, const String& text);
// 按顺序求值，首个命中生效；verbose 为 false 时不写日志（规则测试用）
RuleDecision evaluateRules(const char* sender, const char* text, bool verbose);

String ruleActionLabel(RuleAction action);
String ruleTargetLabel(int8_t target);
bool ruleTargetAvailable(int8_t target);

#endif
