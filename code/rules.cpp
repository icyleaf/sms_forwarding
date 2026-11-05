#include "rules.h"
#include "config.h"
#include "web_handlers.h"

static inline char asciiLower(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// 去除 +86 前缀，用于号码比较（与黑名单、管理员判定保持一致）
String normalizePhone(const String& number) {
  String s = number;
  s.trim();
  if (s.startsWith("+86")) s = s.substring(3);
  return s;
}

// 子串匹配，ASCII 忽略大小写；UTF-8 多字节按字节比较（中文字节不受影响）
bool containsIgnoreCase(const String& haystack, const String& needle) {
  size_t hLen = haystack.length();
  size_t nLen = needle.length();
  if (nLen == 0) return true;
  if (nLen > hLen) return false;
  for (size_t i = 0; i + nLen <= hLen; i++) {
    size_t j = 0;
    while (j < nLen && asciiLower(haystack[i + j]) == asciiLower(needle[j])) j++;
    if (j == nLen) return true;
  }
  return false;
}

bool ruleMatches(const ForwardRule& rule, const String& rawSender, const String& text) {
  String senderKey = normalizePhone(String(rule.sender));
  String textKeys = String(rule.text);

  // 两个字段都为空时永不命中，避免一条空规则吞掉全部短信
  if (senderKey.length() == 0 && textKeys.length() == 0) return false;

  if (senderKey.length() > 0 && !containsIgnoreCase(normalizePhone(rawSender), senderKey)) {
    return false;
  }

  if (textKeys.length() > 0) {
    bool any = false;
    int start = 0;
    int total = (int)textKeys.length();
    while (start <= total) {
      int end = textKeys.indexOf('\n', start);
      if (end < 0) end = total;
      String kw = textKeys.substring(start, end);
      kw.trim();
      if (kw.length() > 0 && containsIgnoreCase(text, kw)) {
        any = true;
        break;
      }
      start = end + 1;
    }
    if (!any) return false;
  }

  return true;
}

RuleDecision evaluateRules(const char* sender, const char* text, bool verbose) {
  String content = String(text);
  content.trim();

  RuleDecision d;
  d.ruleIndex = -1;
  d.action = config.fallbackAction;
  d.target = config.fallbackTarget;
  d.targetFellBack = false;

  for (int i = 0; i < MAX_FORWARD_RULES; i++) {
    const ForwardRule& r = config.rules[i];
    if (!r.enabled) continue;
    if (!ruleMatches(r, String(sender), content)) continue;
    d.ruleIndex = i;
    d.action = r.action;
    d.target = r.target;
    break;
  }

  if (d.action == RULE_ACTION_FORWARD && !ruleTargetAvailable(d.target)) {
    d.target = RULE_TARGET_ALL;
    d.targetFellBack = true;
    if (verbose) {
      logCaptureF("⚠️ 目标不可用，已回落到全部启用通道（%s）\n",
                  d.ruleIndex >= 0 ? config.rules[d.ruleIndex].name : "兜底");
    }
  }

  return d;
}

bool ruleTargetAvailable(int8_t target) {
  if (target == RULE_TARGET_ALL) return true;
  if (target == RULE_TARGET_EMAIL) {
    return config.smtpServer.length() > 0 && config.smtpUser.length() > 0 &&
           config.smtpPass.length() > 0 && config.smtpSendTo.length() > 0;
  }
  if (target >= 0 && target < MAX_PUSH_CHANNELS) {
    return isPushChannelValid(config.pushChannels[target]);
  }
  return false;
}

String ruleActionLabel(RuleAction action) {
  switch (action) {
    case RULE_ACTION_DROP:     return "丢弃";
    case RULE_ACTION_DROP_LOG: return "丢弃并记录";
    default:                   return "转发";
  }
}

String ruleTargetLabel(int8_t target) {
  if (target == RULE_TARGET_ALL)   return "全部启用通道";
  if (target == RULE_TARGET_EMAIL) return "邮件";
  if (target >= 0 && target < MAX_PUSH_CHANNELS) {
    String label = "通道 " + String((int)target + 1);
    if (config.pushChannels[target].name.length() > 0) {
      label += " · " + config.pushChannels[target].name;
    }
    return label;
  }
  return "未知目标";
}
