#ifndef CONFIG_TYPES_H
#define CONFIG_TYPES_H

#include <Arduino.h>

// 推送通道类型
enum PushType {
  PUSH_TYPE_NONE = 0,      // 未启用
  PUSH_TYPE_POST_JSON = 1, // POST JSON格式 {"sender":"xxx","message":"xxx","timestamp":"xxx"}
  PUSH_TYPE_BARK = 2,      // Bark格式 POST {"title":"xxx","body":"xxx"}
  PUSH_TYPE_GET = 3,       // GET请求，参数放URL中
  PUSH_TYPE_DINGTALK = 4,  // 钉钉机器人
  PUSH_TYPE_PUSHPLUS = 5,  // PushPlus
  PUSH_TYPE_SERVERCHAN = 6,// Server酱
  PUSH_TYPE_CUSTOM = 7,    // 自定义模板
  PUSH_TYPE_FEISHU = 8,    // 飞书机器人
  PUSH_TYPE_GOTIFY = 9,    // Gotify
  PUSH_TYPE_TELEGRAM = 10  // Telegram Bot
};

// 最大推送通道数
#define MAX_PUSH_CHANNELS 5

// 推送通道配置（通用设计，支持多种推送方式）
struct PushChannel {
  bool enabled;           // 是否启用
  PushType type;          // 推送类型
  String name;            // 通道名称（用于显示）
  String url;             // 推送URL（webhook地址）
  String key1;            // 额外参数1（如：钉钉secret、pushplus token等）
  String key2;            // 额外参数2（备用）
  String customBody;      // 自定义请求体模板（使用 {sender} {message} {timestamp} {deviceUrl} {phone} 占位符）
};

// 转发规则：命中后的动作
enum RuleAction {
  RULE_ACTION_FORWARD = 0,   // 转发到目标
  RULE_ACTION_DROP = 1,      // 丢弃（日志只记一行，不含内容）
  RULE_ACTION_DROP_LOG = 2   // 丢弃并记录（日志包含发送者与内容）
};

// 规则目标编码：0..MAX_PUSH_CHANNELS-1 为推送通道槽位，负值为特殊目标
#define RULE_TARGET_EMAIL (-1)  // 仅邮件通道
#define RULE_TARGET_ALL   (-2)  // 全部启用通道 + 邮件

// 规则数量与字段长度上限（写入 NVS 前会截断，UTF-8 安全）
#define MAX_FORWARD_RULES 10
#define RULE_NAME_MAX 16
#define RULE_SENDER_MAX 32
#define RULE_TEXT_MAX 128

// 单条转发规则：两个匹配字段都是子串匹配（ASCII 忽略大小写），同时填写时取 AND
struct ForwardRule {
  RuleAction action;                  // 命中后的动作
  bool enabled;                       // 是否参与匹配
  int8_t target;                      // 仅 action == RULE_ACTION_FORWARD 时有效
  char name[RULE_NAME_MAX + 1];       // 显示名称
  char sender[RULE_SENDER_MAX + 1];   // 发送者关键字，留空表示不限制
  char text[RULE_TEXT_MAX + 1];       // 内容关键字，换行分隔多个词，任一命中即可
};

// 配置参数结构体
struct Config {
  String smtpServer;
  int smtpPort;
  String smtpUser;
  String smtpPass;
  String smtpSendTo;
  String adminPhone;
  PushChannel pushChannels[MAX_PUSH_CHANNELS];  // 多推送通道
  String webUser;      // Web管理账号
  String webPass;      // Web管理密码
  String numberBlackList;  // 号码黑名单（换行符分隔）
  String operatorPlmn; // 首选/Fallback 运营商PLMN代码（如 44010，留空为自动）
  String manualPhone;  // 本机号码兜底（CNUM 取不到时用于 {phone}，留空表示不输出）
  ForwardRule rules[MAX_FORWARD_RULES];  // 有序转发规则，首个命中生效
  RuleAction fallbackAction;             // 兜底动作（无规则命中时）
  int8_t fallbackTarget;                 // 兜底目标
};

// 默认Web管理账号密码
#define DEFAULT_WEB_USER "admin"
#define DEFAULT_WEB_PASS "admin123"

// 长短信合并相关定义
#define MAX_CONCAT_PARTS 10       // 最大支持的长短信分段数
#define CONCAT_TIMEOUT_MS 30000   // 长短信等待超时时间(毫秒)
#define MAX_CONCAT_MESSAGES 5     // 最多同时缓存的长短信组数

// 长短信分段结构
struct SmsPart {
  bool valid;           // 该分段是否有效
  String text;          // 分段内容
};

// 长短信缓存结构
struct ConcatSms {
  bool inUse;                           // 是否正在使用
  int refNumber;                        // 参考号
  String sender;                        // 发送者
  String timestamp;                     // 时间戳（使用第一个收到的分段的时间戳）
  int totalParts;                       // 总分段数
  int receivedParts;                    // 已收到的分段数
  unsigned long firstPartTime;          // 收到第一个分段的时间
  SmsPart parts[MAX_CONCAT_PARTS];      // 各分段内容
};

#endif
