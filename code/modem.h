#ifndef MODEM_H
#define MODEM_H

#include "globals.h"

String sendATCommand(const char* cmd, unsigned long timeout);
void modemPowerCycle();
void resetModule();
void modemInit();
bool sendATandWaitOK(const char* cmd, unsigned long timeout);
int getCEREGStatus();
bool waitCEREG();
void applyOperatorConfig();
void blink_short(unsigned long gap_time = 500);
bool sendSMS(const char* phoneNumber, const char* message);

// 查询本机号码（AT+CNUM）并写入缓存；首次查询失败后按 10 分钟冷却重试
String querySimPhoneNumber(unsigned long timeout = 2000);
// 取得用于 {phone} 的号码：CNUM 优先，取不到时回落到 config.manualPhone
String getOwnPhoneNumber();

#endif
