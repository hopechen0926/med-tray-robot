/*
  A3_TaskManager.ino —— 長照送藥托盤機器人：A3 任務管理與互動模組（主控）
  ---------------------------------------------------------------
  開發板：ESP32S3 Dev Module（esp32 by Espressif Systems 2.0.14，TFT_eSPI 需要這個版本）
  函式庫：TFT_eSPI（第 7 週設定好的版本）

  功能：跑整個送藥任務，透過觸控 LCD 和護理師、長者互動，並指揮 A1（移動）與 A2（數藥丸）。
    A3 → A1：GO,<床號>  BACK  STOP  PING
    A1 → A3：ARRIVED,<床號>  HOME  BLOCKED  RESUMED  ERR,<原因>  PONG
    A3 → A2：BASE  CHECK  PING
    A2 → A3：BASE,n1,n2,n3  CHECK,n1,n2,n3  ERR,<原因>  PONG
    以 # 開頭的行是除錯訊息，直接忽略。

  程式依 MIAT 高階合成架構：grafcet0() 是 Controller，action0() 是 Datapath。
  另有一條並行分支 commTask()：收 A1、A2 的訊息、每秒送心跳並判斷是否離線。

  Grafcet0 步驟
    X0 初始化 ──initDone────────────────▶ X1
    X1 待命裝藥 ──按 LOADED──────────────▶ X2
    X2 記錄基準 ──收到 BASE──────────────▶ X3
               ──A2 錯誤／逾時／離線─────▶ X7
    X3 選擇床位 ──按 Bed 1~3─────────────▶ X4
               ──按 RECOUNT──────────────▶ X2
    X4 移動中   ──收到 ARRIVED───────────▶ X5
               ──A1 錯誤／離線──────────▶ X7
    X5 等待簽收 ──按 TAKEN───────────────▶ X6
               ──120 秒沒簽收────────────▶ X7
    X6 拍照驗證 ──正確取藥────────────────▶ X8
               ──藥還在且提醒未滿 2 次───▶ X5
               ──藥還在且已提醒 2 次、拿錯格、A2 錯誤──▶ X7
    X7 通報異常 ──按 HANDLED 且車在外面──▶ X8
               ──按 HANDLED 且車在護理站─▶ X1
    X8 返回     ──收到 HOME──────────────▶ X1
               ──A1 錯誤／離線──────────▶ X7
*/
#include "A3State.h"
#ifndef A3_HOST_SIM
#include "UI.h"
#else
#include "SimUI.h"  // 電腦模擬用（test/ 資料夾）
#endif

void action0();  // 前置宣告

int lastStep = -1;   // 上一輪所在的步驟，用來判斷「剛進入」
int fromStep = -1;   // 從哪一步轉進來
String missionResult = "";

// =====================================================================
//  通訊（並行分支）
// =====================================================================

// 用 USB 假裝的模組：送出的指令印成 ">A1 GO,1"；在 Serial Monitor 輸入 "A1:ARRIVED,1" 假裝它回覆
#if A1_ON_USB
void sendA1(const String &s) { Serial.println(">A1 " + s); }
#else
void sendA1(const String &s) { Serial1.println(s); Serial.println("# to A1: " + s); }
#endif
#if A2_ON_USB
void sendA2(const String &s) { Serial.println(">A2 " + s); }
#else
void sendA2(const String &s) { Serial2.println(s); Serial.println("# to A2: " + s); }
#endif

// 解析 "TAG,a,b,c" 的三個數字
bool parseCounts(const String &s, int *out) {
  int p = s.indexOf(',');
  for (int k = 0; k < BED_COUNT; k++) {
    if (p < 0) return false;
    int q = s.indexOf(',', p + 1);
    out[k] = (q < 0 ? s.substring(p + 1) : s.substring(p + 1, q)).toInt();
    p = q;
  }
  return true;
}

void handleA1(String s) {
  s.trim();
  if (s.length() == 0 || s[0] == '#') return;
  a1LastPong = millis();  // 收到任何訊息都代表還活著
  if (s == "PONG") return;
  if (s.startsWith("ARRIVED")) evArrived = true;
  else if (s == "HOME") evHome = true;
  else if (s == "BLOCKED") blocked = true;
  else if (s == "RESUMED") blocked = false;
  else if (s.startsWith("ERR")) { evA1Err = true; a1ErrText = s.substring(4); }
}

void handleA2(String s) {
  s.trim();
  if (s.length() == 0 || s[0] == '#') return;
  a2LastPong = millis();
  if (s == "PONG") return;
  if (s.startsWith("BASE,")) evBase = parseCounts(s, baseCounts);
  else if (s.startsWith("CHECK,")) evCheck = parseCounts(s, nowCounts);
  else if (s.startsWith("ERR")) { evA2Err = true; a2ErrText = s.substring(4); }
}

// 從序列埠讀一行（非阻塞）
bool readLine(Stream &port, String &buf, String &line) {
  while (port.available()) {
    char c = (char)port.read();
    if (c == '\n' || c == '\r') {
      if (buf.length()) { line = buf; buf = ""; return true; }
    } else if (buf.length() < 48) {
      buf += c;
    }
  }
  return false;
}

String bufUsb = "", bufA1 = "", bufA2 = "";

void commTask() {
  String line;
#if A1_ON_USB || A2_ON_USB
  while (readLine(Serial, bufUsb, line)) {
    if (A1_ON_USB && line.startsWith("A1:")) handleA1(line.substring(3));
    else if (A2_ON_USB && line.startsWith("A2:")) handleA2(line.substring(3));
    else Serial.println(A2_ON_USB ? "# type A1:<msg> or A2:<msg>, e.g. A2:BASE,2,3,1"
                                  : "# type A1:<msg>, e.g. A1:ARRIVED,1");
  }
#endif
#if !A1_ON_USB
  while (readLine(Serial1, bufA1, line)) handleA1(line);
#endif
#if !A2_ON_USB
  while (readLine(Serial2, bufA2, line)) handleA2(line);
#endif
  if (millis() - lastPingMs >= PING_EVERY_MS) {  // 心跳只送給真的接上的模組
    lastPingMs = millis();
#if !A1_ON_USB
    Serial1.println("PING");
#endif
#if !A2_ON_USB
    Serial2.println("PING");
#endif
  }
#if A1_ON_USB
  a1Online = true;  // USB 假裝的模組不檢查心跳
#else
  a1Online = (a1LastPong != 0) && (millis() - a1LastPong < OFFLINE_AFTER_MS);
#endif
#if A2_ON_USB
  a2Online = true;
#else
  a2Online = (a2LastPong != 0) && (millis() - a2LastPong < OFFLINE_AFTER_MS);
#endif
}

// =====================================================================
//  Datapath：判斷與紀錄
// =====================================================================

// 比較 BASE 與 CHECK：別格變少 = 拿錯；該格變 0 = 正確；否則藥還在
int computeVerdict(int slot) {
  for (int j = 0; j < BED_COUNT; j++)
    if (j != slot && nowCounts[j] < baseCounts[j]) return V_WRONG;
  return nowCounts[slot] == 0 ? V_OK : V_STILL;
}

void addLog(int b, const String &result) {
  missionLog[logCount % 10] = {b, result, millis()};
  logCount++;
  Serial.printf("# [A3] log: bed %d -> %s\n", b, result.c_str());
}

// 通知照顧者：目前印在 Serial；要推播到手機時在這裡加上 WiFi 通知
void notifyCaregiver(const String &msg) {
  Serial.println("# [A3] NOTIFY caregiver: " + msg);
}

int currentStep() {
  int xs[9] = {X0, X1, X2, X3, X4, X5, X6, X7, X8};
  for (int k = 0; k < 9; k++) if (xs[k]) return k;
  return -1;
}

// =====================================================================
//  Grafcet0：Controller
// =====================================================================

void rst() {
  X0 = 1;
  X1 = X2 = X3 = X4 = X5 = X6 = X7 = X8 = 0;
  initDone = false;
}

void grafcet0() {
  bool isBed = (btn == BTN_BED1 || btn == BTN_BED2 || btn == BTN_BED3);
  if (X0 == 1 && initDone) {
    X0 = 0; X1 = 1;
  } else if (X1 == 1 && btn == BTN_LOADED) {
    X1 = 0; X2 = 1;
  } else if (X2 == 1 && evBase) {
    X2 = 0; X3 = 1;
  } else if (X2 == 1 && (evA2Err || a2Timeout || !a2Online)) {
    X2 = 0; X7 = 1;
  } else if (X3 == 1 && isBed) {
    X3 = 0; X4 = 1;
  } else if (X3 == 1 && btn == BTN_RECOUNT) {
    X3 = 0; X2 = 1;
  } else if (X4 == 1 && evArrived) {
    X4 = 0; X5 = 1;
  } else if (X4 == 1 && (evA1Err || !a1Online)) {
    X4 = 0; X7 = 1;
  } else if (X5 == 1 && btn == BTN_TAKEN) {
    X5 = 0; X6 = 1;
  } else if (X5 == 1 && signTimeout) {
    X5 = 0; X7 = 1;
  } else if (X6 == 1 && verdict == V_OK) {
    X6 = 0; X8 = 1;
  } else if (X6 == 1 && verdict == V_STILL && reminders < MAX_REMINDERS) {
    X6 = 0; X5 = 1;
  } else if (X6 == 1 && ((verdict == V_STILL && reminders >= MAX_REMINDERS) || verdict == V_WRONG ||
                         evA2Err || a2Timeout)) {
    X6 = 0; X7 = 1;
  } else if (X7 == 1 && btn == BTN_HANDLED && away) {
    X7 = 0; X8 = 1;
  } else if (X7 == 1 && btn == BTN_HANDLED && !away) {
    X7 = 0; X1 = 1;
  } else if (X8 == 1 && evHome) {
    X8 = 0; X1 = 1;
  } else if (X8 == 1 && (evA1Err || !a1Online)) {
    X8 = 0; X7 = 1;
  }
  action0();
}

// =====================================================================
//  Action0：Datapath（entry = 剛進入這一步）
// =====================================================================

void action0() {
  int s = currentStep();
  bool entry = (s != lastStep);
  if (entry) fromStep = lastStep;
  lastStep = s;
  unsigned long now = millis();
  if (entry) stepStartMs = now;

  if (X0 == 1) {  // 初始化
    uiInit();
    Serial.println("# [A3] ready");
    initDone = true;
  }

  if (X1 == 1 && entry) {  // 待命裝藥：結束上一趟任務並記錄
    if (bed > 0 && (fromStep == 8 || fromStep == 7)) addLog(bed, missionResult);
    bed = 0;
    away = false;
    setLeds(false, false);
    uiShowIdle();
  }

  if (X2 == 1) {  // 記錄基準：請 A2 數藥丸
    if (entry) {
      evBase = evA2Err = a2Timeout = false;
      sendA2("BASE");
      uiShowCounting();
    }
    a2Timeout = (now - stepStartMs > A2_REPLY_TIMEOUT_MS);
  }

  if (X3 == 1 && entry) {  // 選擇床位
    uiShowSelect();
  }

  if (X4 == 1) {  // 移動中
    static bool shownBlocked = false;
    if (entry) {
      bed = btn - BTN_BED1 + 1;
      evArrived = evA1Err = false;
      blocked = false;
      shownBlocked = false;
      reminders = 0;
      verdict = V_NONE;
      missionResult = "";
      away = true;
      setLeds(true, false);
      sendA1("GO," + String(bed));
      uiShowMoving();
    } else if (blocked != shownBlocked) {
      shownBlocked = blocked;
      uiShowMoving();
    }
  }

  if (X5 == 1) {  // 等待簽收
    if (entry) {
      if (fromStep == 6) reminders++;  // 驗證後發現藥還在，再提醒一次
      signTimeout = false;
      lastRemindMs = now;
      beep(1500, 300);
      uiShowArrived();
    }
    if (now - lastRemindMs >= REMIND_EVERY_MS) {
      lastRemindMs = now;
      beep(1500, 300);
    }
    signTimeout = (now - stepStartMs > SIGN_TIMEOUT_MS);
  }

  if (X6 == 1) {  // 拍照驗證
    if (entry) {
      evCheck = evA2Err = a2Timeout = false;
      verdict = V_NONE;
      sendA2("CHECK");
      uiShowCounting();
    }
    if (evCheck && verdict == V_NONE) {
      verdict = computeVerdict(bed - 1);
      if (verdict == V_OK) missionResult = "OK";
    }
    a2Timeout = (now - stepStartMs > A2_REPLY_TIMEOUT_MS);
  }

  if (X7 == 1) {  // 通報異常
    if (entry) {
      if (fromStep == 2) alarmReason = evA2Err ? "A2 ERROR" : (a2Timeout ? "A2 NO REPLY" : "A2 OFFLINE");
      else if (fromStep == 4) alarmReason = evA1Err ? "A1 " + a1ErrText : "A1 OFFLINE";
      else if (fromStep == 5) alarmReason = "NO RESPONSE";
      else if (fromStep == 6) alarmReason = (verdict == V_WRONG) ? "WRONG SLOT"
                                          : (verdict == V_STILL) ? "PILLS NOT TAKEN"
                                          : evA2Err ? "A2 ERROR" : "A2 NO REPLY";
      else if (fromStep == 8) alarmReason = "RETURN FAILED";
      else alarmReason = "ERROR";
      // 移動途中或返回途中出錯：A1 已停在半路、沒有可回頭的路線，要人工帶回護理站
      if (fromStep == 4 || fromStep == 8) away = false;
      missionResult = alarmReason;
      setLeds(false, true);
      notifyCaregiver(bed > 0 ? "Bed " + String(bed) + ": " + alarmReason : alarmReason);
      uiShowAlarm();
      beep(2000, 800);
      lastRemindMs = now;
    }
    if (now - lastRemindMs >= 3000) {  // 每 3 秒響一次，直到有人按 HANDLED
      lastRemindMs = now;
      beep(2000, 300);
    }
  }

  if (X8 == 1 && entry) {  // 返回
    evHome = evA1Err = false;
    setLeds(true, false);
    sendA1("BACK");
    uiShowReturning();
  }
}

// =====================================================================

bool lastA1 = false, lastA2 = false;

void setup() {
  Serial.begin(115200);
  delay(800);
  Serial.println("# [A3] booting...");
#if !A1_ON_USB
  Serial1.begin(LINK_BAUD, SERIAL_8N1, A1_RX, A1_TX);
#endif
#if !A2_ON_USB
  Serial2.begin(LINK_BAUD, SERIAL_8N1, A2_RX, A2_TX);
#endif
  Serial.printf("# [A3] LINK_MODE=%d  A1:%s  A2:%s\n", LINK_MODE,
                A1_ON_USB ? "USB(type A1:...)" : "UART", A2_ON_USB ? "USB(type A2:...)" : "UART");
  rst();
}

void loop() {
  commTask();
  if (initDone && (a1Online != lastA1 || a2Online != lastA2)) {  // 連線狀態變了才重畫狀態列
    lastA1 = a1Online;
    lastA2 = a2Online;
    uiDrawStatus();
  }
  btn = initDone ? uiPollButton() : BTN_NONE;
  grafcet0();
  btn = BTN_NONE;
}
