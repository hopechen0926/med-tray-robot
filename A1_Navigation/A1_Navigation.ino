/*
  A1_Navigation.ino —— 長照送藥托盤機器人：A1 移動與導航模組
  ---------------------------------------------------------------
  開發板：ESP32S3 Dev Module（esp32 by Espressif Systems 2.0.14）
  函式庫：VL53L0X（Pololu，第 9 週已安裝）

  功能：收到 A3 的指令後，照路線表把車開到床邊，再沿原路開回護理站。
    A3 → A1：GO,<床號>   照該床位的路線出發
              BACK        沿去程反向返回（會先原地轉 180°，回到後再轉 180°）
              STOP        緊急停車
              PING        心跳（隨時回覆 PONG）
    A1 → A3：ARRIVED,<床號>  HOME  BLOCKED  RESUMED  ERR,<原因>  PONG
    以 # 開頭的行是除錯訊息，A3 直接忽略。

  程式依 MIAT 高階合成架構：grafcet0() 是 Controller，action0() 是 Datapath。
  另有一條並行分支 readLink()：隨時接收指令、回覆心跳、收 STOP。

  Grafcet0 步驟
    X0 初始化 ──initDone──────────────────────▶ X1
    X1 待命   ──cmd = GO 或 BACK（路線已載入）──▶ X2
    X2 載入下一段 ──全部走完──▶ X6
                 ──種類 F──▶ X3  ──種類 T──▶ X4  ──種類 W──▶ X5
    X3 直行指定距離 ──segDone──▶ X2   ──obstacle──▶ X7
    X4 原地轉彎     ──segDone──▶ X2
    X5 直行到牆     ──segDone──▶ X2
    X7 障礙物暫停   ──pathClear──▶ X3
    X3/X4/X5/X7    ──stopRequest 或 segTimeout──▶ X8
    X6 回報到站／到家 ──▶ X1
    X8 停車並回報錯誤 ──▶ X1
*/
#include "A1State.h"
#ifndef A1_HOST_SIM
#include "Hardware.h"
#else
#include "SimHardware.h"  // 電腦模擬用（test/ 資料夾）
#endif

void action0();  // 前置宣告

int pendingCmd = CMD_NONE;
int pendingBed = 0;
String lineBuf = "";
float idealHeading = 0;        // 理想車頭方向：每次轉彎累加目標角度，避免誤差累積
unsigned long pauseStartMs = 0;

// =====================================================================
//  通訊（並行分支）：隨時收指令
// =====================================================================

void sendLine(const String &s) {
  a3Link->println(s);
  if (a3Link != &Serial) Serial.println("# sent: " + s);
}

void handleLine(String s) {
  s.trim();
  s.toUpperCase();
  if (s.length() == 0 || s[0] == '#') return;
  if (s == "PING") { sendLine("PONG"); return; }
  if (s == "STOP") { stopRequest = true; return; }
  if (s == "STATUS") {  // 除錯用：印出目前感測值
    Serial.printf("# tof=%d cm (%s)  yaw=%.1f deg  dist=%.1f cm  encL=%ld  encR=%ld\n",
                  tofCm, tofReady ? "ok" : "INIT FAILED", yawDeg, distanceCm, (long)encL, (long)encR);
    return;
  }
  if (s == "CAL") {  // 重新校正陀螺儀（只在待命時，車子要靜止）
    if (X1 == 1) gyroCalibrate();
    else Serial.println("# CAL only in X1 (idle)");
    return;
  }
  if (s == "BACK") { pendingCmd = CMD_BACK; return; }
  if (s.startsWith("GO,")) {
    pendingBed = s.substring(3).toInt();
    pendingCmd = CMD_GO;
    return;
  }
  Serial.println("# unknown command: " + s);
}

void readLink() {
  while (a3Link && a3Link->available()) {
    char c = (char)a3Link->read();
    if (c == '\n' || c == '\r') {
      if (lineBuf.length()) handleLine(lineBuf);
      lineBuf = "";
    } else if (lineBuf.length() < 32) {
      lineBuf += c;
    }
  }
}

// =====================================================================
//  Datapath：路線與運動
// =====================================================================

// 去程：複製該床位的路線
bool loadForward(int b) {
  if (b < 1 || b > BED_COUNT) return false;
  planLen = ROUTE_LEN[b - 1];
  for (int i = 0; i < planLen; i++) plan[i] = ROUTES[b - 1][i];
  recordLen = 0;
  hasRecord = false;
  return true;
}

// 返回：轉 180° → 反向走去程實際走過的路（轉彎方向相反）→ 再轉 180° 回到出發時的方向
bool loadBackward() {
  if (!hasRecord || recordLen + 2 > MAX_SEGMENTS) return false;
  planLen = 0;
  plan[planLen++] = {'T', 180};
  for (int i = recordLen - 1; i >= 0; i--) {
    Segment s = record[i];
    if (s.type == 'T') s.value = -s.value;
    plan[planLen++] = s;
  }
  plan[planLen++] = {'T', 180};
  return true;
}

void recordSegment(char type, int value) {
  if (returning || recordLen >= MAX_SEGMENTS) return;
  record[recordLen++] = {type, value};
}

// 直行並用偏航角修正方向：車頭偏右（yaw 大於目標）就讓左輪慢、右輪快
void driveStraight(int pwm) {
  float err = idealHeading - yawDeg;
  int corr = (int)(KP_HEADING * err);
  setMotors(constrain(pwm + corr, 0, 255), constrain(pwm - corr, 0, 255));
}

void finishSegment() {
  stopMotors();
  segIndex++;
  segDone = true;
}

bool timedOut() { return millis() - segStartMs > SEGMENT_TIMEOUT_MS; }

// =====================================================================
//  Grafcet0：Controller
// =====================================================================

void rst() {
  X0 = 1;
  X1 = X2 = X3 = X4 = X5 = X6 = X7 = X8 = 0;
  initDone = false;
  cmd = CMD_NONE;
  stopRequest = false;
}

void grafcet0() {
  if (X0 == 1 && initDone) {
    X0 = 0; X1 = 1;
  } else if (X1 == 1 && (cmd == CMD_GO || cmd == CMD_BACK)) {
    X1 = 0; X2 = 1;
  } else if ((X3 == 1 || X4 == 1 || X5 == 1 || X7 == 1) && stopRequest) {
    X3 = X4 = X5 = X7 = 0; X8 = 1;
  } else if ((X3 == 1 || X4 == 1 || X5 == 1) && segTimeout) {
    X3 = X4 = X5 = 0; X8 = 1;
  } else if (X2 == 1 && allDone) {
    X2 = 0; X6 = 1;
  } else if (X2 == 1 && segType == 'F') {
    X2 = 0; X3 = 1;
  } else if (X2 == 1 && segType == 'T') {
    X2 = 0; X4 = 1;
  } else if (X2 == 1 && segType == 'W') {
    X2 = 0; X5 = 1;
  } else if (X3 == 1 && obstacle) {
    X3 = 0; X7 = 1;
  } else if ((X3 == 1 || X4 == 1 || X5 == 1) && segDone) {
    X3 = X4 = X5 = 0; X2 = 1;
  } else if (X7 == 1 && pathClear) {
    X7 = 0; X3 = 1;
  } else if (X6 == 1) {
    X6 = 0; X1 = 1;
  } else if (X8 == 1) {
    X8 = 0; X1 = 1;
  }
  action0();
}

// =====================================================================
//  Action0：Datapath
// =====================================================================

void action0() {
  if (X0 == 1) {  // 初始化：車子要靜止，陀螺儀才校正得準
    bool ok = hardwareInit();
    Serial.println(ok ? "# [A1] ready. commands: GO,1~3 / BACK / STOP / PING / STATUS / CAL"
                      : "# [A1] ready, but some sensor failed (see above)");
    initDone = true;
  }

  if (X1 == 1) {  // 待命：接受指令並載入路線
    stopRequest = false;
    if (cmd == CMD_NONE && pendingCmd != CMD_NONE) {
      int c = pendingCmd;
      pendingCmd = CMD_NONE;
      if (c == CMD_GO && loadForward(pendingBed)) {
        bed = pendingBed; returning = false; cmd = CMD_GO;
      } else if (c == CMD_BACK && loadBackward()) {
        returning = true; cmd = CMD_BACK;
      } else {
        sendLine(c == CMD_GO ? "ERR,BAD_BED" : "ERR,NO_ROUTE");
      }
      if (cmd != CMD_NONE) {
        segIndex = 0;
        idealHeading = yawDeg;
      }
    }
  }

  if (X2 == 1) {  // 載入下一段
    cmd = CMD_NONE;
    segDone = obstacle = pathClear = segTimeout = false;
    allDone = (segIndex >= planLen);
    segType = allDone ? 0 : plan[segIndex].type;
    segStartCm = distanceCm;
    segStartYaw = yawDeg;
    segStartMs = millis();
    if (!allDone)
      Serial.printf("# [A1] segment %d/%d: %c %d\n", segIndex + 1, planLen, segType, plan[segIndex].value);
  }

  if (X3 == 1) {  // 直行指定距離
    if (blockedSent) {  // 剛從暫停回來
      sendLine("RESUMED");
      blockedSent = false;
      obstacle = pathClear = false;
      segStartMs += millis() - pauseStartMs;  // 暫停的時間不算在逾時內
    }
    float traveled = distanceCm - segStartCm;
    float remaining = plan[segIndex].value - traveled;
    if (remaining <= 0) {
      recordSegment('F', (int)(traveled + 0.5f));
      finishSegment();
    } else if (tofCm < OBSTACLE_CM) {
      stopMotors();
      obstacle = true;
    } else {
      driveStraight(remaining < SLOW_ZONE_CM ? PWM_SLOW : PWM_CRUISE);
      segTimeout = timedOut();
    }
  }

  if (X4 == 1) {  // 原地轉彎
    int target = plan[segIndex].value;
    float turned = yawDeg - segStartYaw;
    bool reached = (target > 0) ? (turned >= target - TURN_EARLY_DEG)
                                : (turned <= target + TURN_EARLY_DEG);
    if (reached) {
      idealHeading += target;
      recordSegment('T', target);
      finishSegment();
    } else {
      if (target > 0) setMotors(PWM_TURN, -PWM_TURN);   // 右轉：左輪前進、右輪後退
      else setMotors(-PWM_TURN, PWM_TURN);
      segTimeout = timedOut();
    }
  }

  if (X5 == 1) {  // 直行到牆：量到前方剩設定距離就停
    int stopCm = plan[segIndex].value;
    if (tofCm <= stopCm) {
      recordSegment('F', (int)(distanceCm - segStartCm + 0.5f));
      finishSegment();
    } else {
      driveStraight(tofCm < stopCm + SLOW_ZONE_CM ? PWM_SLOW : PWM_CRUISE);
      segTimeout = timedOut();
    }
  }

  if (X6 == 1) {  // 回報
    stopMotors();
    if (returning) {
      sendLine("HOME");
      hasRecord = false;
    } else {
      sendLine("ARRIVED," + String(bed));
      hasRecord = true;
    }
  }

  if (X7 == 1) {  // 障礙物暫停：移開並維持 CLEAR_MS 才繼續
    stopMotors();
    if (!blockedSent) {
      sendLine("BLOCKED");
      blockedSent = true;
      pauseStartMs = millis();
      clearSinceMs = 0;
    }
    if (tofCm >= OBSTACLE_CM + 5) {
      if (clearSinceMs == 0) clearSinceMs = millis();
      else if (millis() - clearSinceMs >= CLEAR_MS) pathClear = true;
    } else {
      clearSinceMs = 0;
    }
  }

  if (X8 == 1) {  // 停車並回報
    stopMotors();
    sendLine(stopRequest ? "ERR,STOPPED" : "ERR,TIMEOUT");
    stopRequest = segTimeout = false;
    blockedSent = false;
    hasRecord = false;  // 路線中斷，不能自動返回，要人工把車帶回
  }
}

// =====================================================================
//  除錯（並行分支）：定時印出目前步驟與感測值
//  以 # 開頭，接 A3 時 A3 會直接忽略
// =====================================================================

unsigned long lastDebugMs = 0;

int activeStep() {
  int xs[] = {X0, X1, X2, X3, X4, X5, X6, X7, X8};
  for (int i = 0; i < 9; i++) if (xs[i] == 1) return i;
  return -1;
}

void debugPrint() {
  if (DEBUG_PRINT_MS == 0 || millis() - lastDebugMs < DEBUG_PRINT_MS) return;
  lastDebugMs = millis();
  if (!tofReady) Serial.printf("# X%d  tof=INIT FAILED", activeStep());
  else if (tofCm >= 999) Serial.printf("# X%d  tof=out of range (raw=%d)", activeStep(), tofRawMm);
  else Serial.printf("# X%d  tof=%d cm", activeStep(), tofCm);
  Serial.printf("  yaw=%.1f deg  dist=%.1f cm  encL=%ld  encR=%ld\n",
                yawDeg, distanceCm, (long)encL, (long)encR);
}

// =====================================================================

void setup() {
  Serial.begin(115200);
  delay(800);
#if A3_LINK_UART && !defined(A1_HOST_SIM)  // 電腦模擬一律走 Serial
  Serial1.begin(LINK_BAUD, SERIAL_8N1, A3_LINK_RX, A3_LINK_TX);
  a3Link = &Serial1;
#else
  a3Link = &Serial;
#endif
  rst();
}

void loop() {
  updateSensors();
  readLink();
  grafcet0();
  debugPrint();
}
