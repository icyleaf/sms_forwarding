#include "modem.h"
#include "web_handlers.h"

// 发送AT命令并获取响应
String sendATCommand(const char* cmd, unsigned long timeout) {
  while (Serial1.available()) Serial1.read();
  Serial1.println(cmd);
  
  unsigned long start = millis();
  String resp = "";
  while (millis() - start < timeout) {
    if (Serial1.available()) {
      char c = Serial1.read();
      resp += c;
      if (resp.indexOf("OK") >= 0 || resp.indexOf("ERROR") >= 0) {
        // 读取剩余数据（最多 50ms）
        unsigned long t = millis();
        while (millis() - t < 50) {
          if (Serial1.available()) resp += (char)Serial1.read();
          server.handleClient();
        }
        return resp;
      }
    }
    server.handleClient();
  }
  return resp;
}

// 解析 AT+CNUM 响应中的号码（形如 +CNUM: "line1","+8613800138000",145）
static String parseCnumResponse(const String& resp) {
  int idx = resp.indexOf("+CNUM:");
  if (idx < 0) return "";
  int q1 = resp.indexOf(",\"", idx);
  if (q1 < 0) return "";
  int q2 = resp.indexOf("\"", q1 + 2);
  if (q2 <= q1) return "";
  String num = resp.substring(q1 + 2, q2);
  num.trim();
  return num;
}

// 查询本机号码并写入缓存。AT+CNUM 读取 SIM 卡 MSISDN 文件，多数国内卡可能为空。
String querySimPhoneNumber(unsigned long timeout) {
  lastCnumQueryMs = millis();
  String num = parseCnumResponse(sendATCommand("AT+CNUM", timeout));
  if (num.length() > 0) {
    simPhoneNumber = num;
  }
  return num;
}

// 供 {phone} 使用：CNUM 优先，失败后按 10 分钟冷却惰性重试，最后回落到手动配置
#define CNUM_RETRY_INTERVAL_MS (10UL * 60UL * 1000UL)
String getOwnPhoneNumber() {
  if (simPhoneNumber.length() == 0) {
    unsigned long now = millis();
    if (lastCnumQueryMs == 0 || now - lastCnumQueryMs >= CNUM_RETRY_INTERVAL_MS) {
      querySimPhoneNumber(2000);
      if (simPhoneNumber.length() == 0) {
        logCaptureLn(String("⚠️ 无法获取本机号码（SIM卡未写入 MSISDN），{phone} 使用兜底配置"));
      }
    }
  }
  if (simPhoneNumber.length() > 0) return simPhoneNumber;
  return config.manualPhone;
}

// 新增"模组断电重启"函数
void modemPowerCycle() {
  pinMode(MODEM_EN_PIN, OUTPUT);

  logCaptureLn(String("EN 拉低：关闭模组"));
  digitalWrite(MODEM_EN_PIN, LOW);
  delay(1200);  // 关机时间给够

  logCaptureLn(String("EN 拉高：开启模组"));
  digitalWrite(MODEM_EN_PIN, HIGH);
  delay(6000);  // 等模组完全启动再发AT（关键）
}

// 重启模组（EN引脚断电重启 + 重新初始化）
void resetModule() {
  logCaptureLn(String("正在硬重启模组（EN 断电重启）..."));
  modemPowerCycle();
  modemInit();
}

// 模组 AT 初始化流程（setup 中调用，resetModule 后也调用）
void modemInit() {
  // 清掉上电噪声/残留
  while (Serial1.available()) Serial1.read();

  while (!sendATandWaitOK("AT", 1000)) {
    logCaptureLn(String("AT未响应，重试..."));
    blink_short();
  }
  logCaptureLn(String("模组AT响应正常"));

  //判断型号，做一些特定操作
  bool need_set_CGACT = true;
  String resp = sendATCommand("ATI", 2000);
  logCaptureLn(String("ATI响应: " + resp));
  if (resp.indexOf("OK") >= 0) {
    // 解析ATI响应
    String manufacturer = "未知";
    String model = "未知";
    String version = "未知";
    
    // 按行解析
    int lineStart = 0;
    int lineNum = 0;
    for (int i = 0; i < resp.length(); i++) {
      if (resp.charAt(i) == '\n' || i == resp.length() - 1) {
        String line = resp.substring(lineStart, i);
        line.trim();
        if (line.length() > 0 && line != "ATI" && line != "OK") {
          lineNum++;
          if (lineNum == 1) manufacturer = line;
          else if (lineNum == 2) model = line;
          else if (lineNum == 3) version = line;
        }
        lineStart = i + 1;
      }
    }
    //这个模组这条命令有bug
    if(model == "ML307Y") need_set_CGACT = false;
  }

  if(need_set_CGACT) {
    while (!sendATandWaitOK("AT+CGACT=0,1", 5000)) {
      logCaptureLn(String("设置CGACT失败，重试..."));
      blink_short();
    }
    logCaptureLn(String("已禁用数据连接(AT+CGACT=0,1)，防止流量消耗"));
  } else {
    logCaptureLn(String("该型号无法配置(AT+CGACT=0,1)，跳过该命令，会不会消耗流量？自求多福"));
  }
  while (!sendATandWaitOK("AT+CNMI=2,2,0,0,0", 1000)) {
    logCaptureLn(String("设置CNMI失败，重试..."));
    blink_short();
  }
  logCaptureLn(String("CNMI参数设置完成"));
  while (!sendATandWaitOK("AT+CMGF=0", 1000)) {
    logCaptureLn(String("设置PDU模式失败，重试..."));
    blink_short();
  }
  logCaptureLn(String("PDU模式设置完成"));

  // 第一阶段：如果配置了首选/Fallback运营商，优先应用；否则保持自动选网
  if (config.operatorPlmn.length() > 0) {
    logCaptureLn(String("优先连接首选/Fallback运营商: ") + config.operatorPlmn);
    applyOperatorConfig();
  }

  int ceregRetry = 0;
  while (!waitCEREG() && ceregRetry < 25) {
    ceregRetry++;
    logCaptureLn(String("等待网络注册 (") + String(ceregRetry) + "/25)...");
    blink_short(800);
  }

  // 第二阶段：如果指定运营商未成功注册，尝试回退到自动选网
  if (!waitCEREG() && config.operatorPlmn.length() > 0) {
    logCaptureLn(String("首选运营商注册超时，尝试自动搜网回退..."));
    sendATandWaitOK("AT+COPS=0", 10000);
    int autoRetry = 0;
    while (!waitCEREG() && autoRetry < 15) {
      autoRetry++;
      logCaptureLn(String("等待自动选网注册 (") + String(autoRetry) + "/15)...");
      blink_short(800);
    }
  }

  if (waitCEREG()) {
    logCaptureLn(String("4G网络已注册就绪"));
    modemReady = true;
  } else {
    logCaptureLn(String("⚠️ 网络注册超时（无SIM卡或信号差），系统将在后台持续守护自愈"));
    modemReady = false;
  }

  // 启动时查询一次本机号码并缓存，供自定义模板的 {phone} 使用
  querySimPhoneNumber(3000);
  if (simPhoneNumber.length() > 0) {
    logCaptureLn(String("本机号码: ") + simPhoneNumber);
  } else {
    logCaptureLn(String("本机号码未知（SIM卡未写入 MSISDN），发送时按需重试"));
  }
}

// 应用运营商锁定设置
void applyOperatorConfig() {
  if (config.operatorPlmn.length() > 0) {
    logCaptureLn(String("锁定运营商 PLMN: ") + config.operatorPlmn);
    String cmd = "AT+COPS=1,2,\"" + config.operatorPlmn + "\"";
    sendATandWaitOK(cmd.c_str(), 15000);
  } else {
    logCaptureLn(String("恢复自动搜网模式 (AT+COPS=0)"));
    sendATandWaitOK("AT+COPS=0", 10000);
  }
}

void blink_short(unsigned long gap_time) {
  digitalWrite(LED_BUILTIN, LOW);
  delay(50);
  digitalWrite(LED_BUILTIN, HIGH);
  delay(gap_time);
}

bool sendATandWaitOK(const char* cmd, unsigned long timeout) {
  while (Serial1.available()) Serial1.read();
  Serial1.println(cmd);
  unsigned long start = millis();
  String resp = "";
  while (millis() - start < timeout) {
    if (Serial1.available()) {
      char c = Serial1.read();
      resp += c;
      if (resp.indexOf("OK") >= 0) return true;
      if (resp.indexOf("ERROR") >= 0) return false;
    }
    server.handleClient();
  }
  return false;
}

// 获取当前CEREG数字状态码（-1=无响应, 0=未注册, 1=本地注册, 2=搜索中, 3=拒绝, 5=漫游注册, 11=紧急受限）
int getCEREGStatus() {
  String resp = sendATCommand("AT+CEREG?", 2000);
  int idx = resp.indexOf("+CEREG:");
  if (idx >= 0) {
    int comma = resp.indexOf(',', idx);
    if (comma >= 0) {
      String stat = resp.substring(comma + 1);
      stat.trim();
      return stat.toInt();
    }
  }
  return -1;
}

// 检测网络注册状态（LTE/4G）
// CEREG状态: 1=已注册本地, 5=已注册漫游
bool waitCEREG() {
  int stat = getCEREGStatus();
  return (stat == 1 || stat == 5);
}

// 发送短信（PDU模式）
bool sendSMS(const char* phoneNumber, const char* message) {
  logCaptureLn(String("准备发送短信..."));
  logCapture(String("目标号码: ")); logCaptureLn(String(phoneNumber));
  logCapture(String("短信内容: ")); logCaptureLn(String(message));

  // 使用pdulib编码PDU
  pdu.setSCAnumber();  // 使用默认短信中心
  int pduLen = pdu.encodePDU(phoneNumber, message);
  
  if (pduLen < 0) {
    logCapture(String("PDU编码失败，错误码: "));
    logCaptureLn(String(pduLen));
    return false;
  }
  
  logCapture(String("PDU数据: ")); logCaptureLn(String(pdu.getSMS()));
  logCapture(String("PDU长度: ")); logCaptureLn(String(pduLen));
  
  // 发送AT+CMGS命令
  String cmgsCmd = "AT+CMGS=";
  cmgsCmd += pduLen;
  
  while (Serial1.available()) Serial1.read();
  Serial1.println(cmgsCmd);
  
  // 等待 > 提示符
  unsigned long start = millis();
  bool gotPrompt = false;
  while (millis() - start < 5000) {
    if (Serial1.available()) {
      char c = Serial1.read();
      logCapture(String(c));
      if (c == '>') {
        gotPrompt = true;
        break;
      }
    }
    server.handleClient();
  }
  
  if (!gotPrompt) {
    logCaptureLn(String("未收到>提示符"));
    return false;
  }
  
  // 发送PDU数据
  Serial1.print(pdu.getSMS());
  Serial1.write(0x1A);  // Ctrl+Z 结束
  
  // 等待响应
  start = millis();
  String resp = "";
  while (millis() - start < 30000) {
    while (Serial1.available()) {
      char c = Serial1.read();
      resp += c;
      logCapture(String(c));
      if (resp.indexOf("OK") >= 0) {
        logCaptureLn(String("\n短信发送成功"));
        return true;
      }
      if (resp.indexOf("ERROR") >= 0) {
        logCaptureLn(String("\n短信发送失败"));
        return false;
      }
    }
    server.handleClient();
  }
  logCaptureLn(String("短信发送超时"));
  return false;
}
