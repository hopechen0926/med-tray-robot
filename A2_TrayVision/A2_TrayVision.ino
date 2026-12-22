/*
  A2_TrayVision.ino —— 長照送藥托盤機器人：A2 托盤視覺確認模組
  ---------------------------------------------------------------
  開發板：ESP32S3 Dev Module（esp32 by Espressif Systems 2.0.14）

  功能：收到 A3 的指令後拍藥盤照片，每一格各數一次藥丸，回報顆數。
    A3 → A2：BASE   拍照並記錄每格的基準顆數
              CHECK  拍照並回報每格目前的顆數
              PING   心跳
    A2 → A3：BASE,n1,n2,n3   CHECK,n1,n2,n3   ERR,原因   PONG
    以 # 開頭的行是除錯訊息，A3 收到時直接忽略。

  程式依 MIAT 高階合成架構撰寫：
    grafcet0()  Controller：只負責「目前在哪一步、何時轉移」
    action0()   Datapath ：每一步要做的事（拍照、影像處理、回報）

  Grafcet0 步驟
    X0 初始化  ──initDone──────────────▶ X1
    X1 待命    ──cmd = BASE 或 CHECK──▶ X2
               ──cmd = PING──────────▶ X7
    X2 擷取影像 ──frameOk──────────────▶ X3
               ──frameFail 且 retry < 3──▶ X2（重拍）
               ──frameFail 且 retry ≥ 3──▶ X6
    X3 影像前處理 ─────────────────────▶ X4
    X4 分格 BLOB 計數 ─────────────────▶ X5
    X5 回報結果 ──────────────────────▶ X1
    X6 回報錯誤 ──────────────────────▶ X1
    X7 回覆 PONG ─────────────────────▶ X1

  相機到貨前：A2State.h 保持 IMAGE_SOURCE_PHONE = 1，用手機拍照上傳（同 CoinLab）。
  指令可從 Serial Monitor 輸入（115200，換行字元選 NL），或在除錯網頁按按鈕。
*/
#include "A2State.h"
#ifndef A2_HOST_SIM
#include "Camera.h"
#include "DebugWeb.h"
#else
#include "SimStubs.h"  // 只在電腦上做 Grafcet 模擬時使用（test/ 資料夾）
#endif

void action0();  // 前置宣告：grafcet0() 會呼叫

bool cameraReady = false;
String lineBuf = "";
uint32_t t0 = 0;

// =====================================================================
//  Datapath：各步驟用到的小函式
// =====================================================================

void lightOn() {
  if (LIGHT_PIN >= 0) digitalWrite(LIGHT_PIN, HIGH);
}

void lightOff() {
  if (LIGHT_PIN >= 0) digitalWrite(LIGHT_PIN, LOW);
}

// 非阻塞讀一行指令；沒有完整指令時回傳 CMD_NONE
int readCommand() {
  while (a3Link && a3Link->available()) {
    char c = (char)a3Link->read();
    if (c == '\n' || c == '\r') {
      String s = lineBuf;
      lineBuf = "";
      s.trim();
      s.toUpperCase();
      if (s == "BASE") return CMD_BASE;
      if (s == "CHECK") return CMD_CHECK;
      if (s == "PING") return CMD_PING;
      if (s.length() > 0 && s[0] != '#') Serial.printf("# unknown command: %s\n", s.c_str());
    } else if (lineBuf.length() < 32) {
      lineBuf += c;
    }
  }
  if (webCmd != CMD_NONE) {  // 除錯網頁按鈕
    int c = webCmd;
    webCmd = CMD_NONE;
    return c;
  }
  return CMD_NONE;
}

// A21 影像擷取：成功時 frame[] 內是 160×120 RGB565
bool captureFrame() {
#if IMAGE_SOURCE_PHONE || defined(A2_HOST_SIM)  // 電腦模擬一律用手機模式
  return hasUploadedFrame;            // 手機模式：用最近一次上傳的照片
#else
  if (!cameraReady) return false;
  return cameraCapture(frame);
#endif
}

// A25 結果回報：送給 A3（並在 USB Serial 印出除錯訊息）
void sendCounts(const char *tag) {
  String s = tag;
  for (int k = 0; k < ROI_COUNT; k++) {
    s += ',';
    s += result.counts[k];
  }
  a3Link->println(s);
  if (a3Link != &Serial) Serial.println("# sent: " + s);
}

void sendLine(const String &s) {
  a3Link->println(s);
  if (a3Link != &Serial) Serial.println("# sent: " + s);
}

// =====================================================================
//  Grafcet0：Controller
// =====================================================================

void rst() {
  X0 = 1;
  X1 = X2 = X3 = X4 = X5 = X6 = X7 = 0;
  initDone = false;
  cmd = CMD_NONE;
  frameOk = frameFail = false;
  retry = 0;
}

void grafcet0() {
  if (X0 == 1 && initDone) {
    X0 = 0; X1 = 1;
  } else if (X1 == 1 && (cmd == CMD_BASE || cmd == CMD_CHECK)) {
    X1 = 0; X2 = 1;
  } else if (X1 == 1 && cmd == CMD_PING) {
    X1 = 0; X7 = 1;
  } else if (X2 == 1 && frameOk) {
    X2 = 0; X3 = 1;
  } else if (X2 == 1 && frameFail && retry >= MAX_RETRY) {
    X2 = 0; X6 = 1;
  } else if (X3 == 1) {
    X3 = 0; X4 = 1;
  } else if (X4 == 1) {
    X4 = 0; X5 = 1;
  } else if (X5 == 1) {
    X5 = 0; X1 = 1;
  } else if (X6 == 1) {
    X6 = 0; X1 = 1;
  } else if (X7 == 1) {
    X7 = 0; X1 = 1;
  }
  action0();
}

// =====================================================================
//  Action0：Datapath（每一步要做的事）
// =====================================================================

void action0() {
  if (X0 == 1) {  // 初始化
    if (LIGHT_PIN >= 0) { pinMode(LIGHT_PIN, OUTPUT); lightOff(); }
#if !IMAGE_SOURCE_PHONE && !defined(A2_HOST_SIM)
    cameraReady = cameraInit();
#endif
    webInit();
    Serial.println("# [A2] ready. commands: BASE / CHECK / PING");
    initDone = true;
  }

  if (X1 == 1) {  // 待命：等指令
    if (cmd == CMD_NONE) cmd = readCommand();
  }

  if (X2 == 1) {  // 擷取影像
    if (cmd != CMD_NONE) {  // 剛進入這一步：記下這次的模式
      mode = (cmd == CMD_BASE) ? MODE_BASE : MODE_CHECK;
      cmd = CMD_NONE;
      retry = 0;
      lightOn();
#if !IMAGE_SOURCE_PHONE && !defined(A2_HOST_SIM)
      delay(50);  // 等補光穩定
#endif
    }
    frameOk = captureFrame();
    frameFail = !frameOk;
    if (frameFail) {
      retry++;
      Serial.printf("# [A2] capture failed (%d/%d)\n", retry, MAX_RETRY);
#if !IMAGE_SOURCE_PHONE && !defined(A2_HOST_SIM)
      delay(100);
#endif
    }
  }

  if (X3 == 1) {  // 影像前處理：灰階 → 分格二值化 → 補洞
    t0 = micros();
    vision::preprocess(frame, FRAME_HIGH_BYTE_FIRST, ROIS, ROI_COUNT, params, result);
  }

  if (X4 == 1) {  // 分格 BLOB 計數
    vision::countBlobs(ROIS, ROI_COUNT, params, result);
  }

  if (X5 == 1) {  // 回報結果
    lightOff();
    if (mode == MODE_BASE) {
      for (int k = 0; k < ROI_COUNT; k++) baseCounts[k] = result.counts[k];
      hasBase = true;
      sendCounts("BASE");
    } else {
      sendCounts("CHECK");
    }
    lastError = "";
    resultSeq++;
    Serial.printf("# [A2] %s done in %lu us, found %d blobs, paper %d/%d/%d\n",
                  mode == MODE_BASE ? "BASE" : "CHECK", (unsigned long)(micros() - t0),
                  result.found, result.paper[0], result.paper[1], result.paper[2]);
  }

  if (X6 == 1) {  // 回報錯誤
    lightOff();
    lastError = IMAGE_SOURCE_PHONE ? "NO_FRAME" : "CAMERA";
    sendLine("ERR," + lastError);
    resultSeq++;
  }

  if (X7 == 1) {  // 心跳
    cmd = CMD_NONE;
    sendLine("PONG");
  }
}

// =====================================================================

void setup() {
  Serial.begin(115200);
  delay(800);
#if A3_LINK_UART && !defined(A2_HOST_SIM)  // 電腦模擬一律走 Serial
  Serial1.begin(LINK_BAUD, SERIAL_8N1, A3_LINK_RX, A3_LINK_TX);
  a3Link = &Serial1;
#else
  a3Link = &Serial;
#endif
  rst();
}

void loop() {
  grafcet0();
  webLoop();
}
