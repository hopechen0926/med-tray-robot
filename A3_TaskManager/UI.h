/*
  UI.h —— A3 的人機介面：觸控 LCD 畫面、按鈕、蜂鳴器、LED
  ---------------------------------------------------------------
  使用第 7 週的 TFT_eSPI（User_Setup.h 用 eeclass 提供的版本，並加上 #define TOUCH_CS 16）。
  LCD 內建字型不支援中文，畫面用英文；之後要中文可改用 TFT_eSPI 的平滑字型（.vlw）。
  Grafcet 只透過這裡的 uiShow…() 與 uiPollButton() 碰畫面，電腦模擬時整個換成 test/SimUI.h。
*/
#pragma once
#include "A3State.h"
#include <TFT_eSPI.h>

TFT_eSPI tft = TFT_eSPI();

// 畫面 320×240（橫向）；上方 30 px 是狀態列
const int SCR_W = 320, SCR_H = 240, BAR_H = 30;

struct Button {
  int id;
  int x, y, w, h;
  uint16_t color;
  const char *label;
  bool enabled;
};
Button buttons[4];
int buttonCount = 0;
bool touchHeld = false;

// ---------------- 小工具 ----------------
static void clearBody() { tft.fillRect(0, BAR_H, SCR_W, SCR_H - BAR_H, TFT_BLACK); buttonCount = 0; }

static void text(const String &s, int x, int y, int font, uint16_t color) {
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, TFT_BLACK);
  tft.drawString(s, x, y, font);
}

static void addButton(int id, int x, int y, int w, int h, uint16_t color, const char *label, bool enabled = true) {
  if (buttonCount >= 4) return;
  buttons[buttonCount++] = {id, x, y, w, h, color, label, enabled};
  uint16_t c = enabled ? color : TFT_DARKGREY;
  tft.fillRoundRect(x, y, w, h, 10, c);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, c);
  tft.drawString(label, x + w / 2, y + h / 2, 4);
}

// ---------------- 狀態列：A1、A2 連線燈 ----------------
void uiDrawStatus() {
  tft.fillRect(0, 0, SCR_W, BAR_H, TFT_NAVY);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("Med Delivery Robot", 8, BAR_H / 2, 2);
  tft.fillCircle(240, BAR_H / 2, 6, a1Online ? TFT_GREEN : TFT_RED);
  tft.drawString("A1", 250, BAR_H / 2, 2);
  tft.fillCircle(280, BAR_H / 2, 6, a2Online ? TFT_GREEN : TFT_RED);
  tft.drawString("A2", 290, BAR_H / 2, 2);
}

// ---------------- 各步驟的畫面 ----------------
void uiShowIdle() {  // X1
  clearBody();
  text("Put medicine in the tray,", SCR_W / 2, 55, 2, TFT_WHITE);
  text("then press LOADED.", SCR_W / 2, 75, 2, TFT_WHITE);
  int n = logCount < 3 ? logCount : 3;
  for (int i = 0; i < n; i++) {
    const LogEntry &e = missionLog[(logCount - 1 - i) % 10];
    text("Bed " + String(e.bed) + ": " + e.result, SCR_W / 2, 105 + i * 18, 2, TFT_LIGHTGREY);
  }
  addButton(BTN_LOADED, 60, 170, 200, 55, TFT_BLUE, "LOADED");
}

void uiShowCounting() {  // X2、X6
  clearBody();
  text("Counting pills...", SCR_W / 2, 130, 4, TFT_YELLOW);
}

void uiShowSelect() {  // X3
  clearBody();
  text("Pills per slot:", SCR_W / 2, 48, 2, TFT_WHITE);
  for (int k = 0; k < BED_COUNT; k++) {
    String s = "Slot " + String(k + 1) + ": " + String(baseCounts[k]);
    text(s, 55 + k * 105, 72, 2, baseCounts[k] > 0 ? TFT_GREEN : TFT_DARKGREY);
  }
  text("Deliver to:", SCR_W / 2, 100, 2, TFT_WHITE);
  for (int k = 0; k < BED_COUNT; k++) {
    static const char *labels[3] = {"Bed 1", "Bed 2", "Bed 3"};
    addButton(BTN_BED1 + k, 10 + k * 103, 118, 95, 55, TFT_BLUE, labels[k], baseCounts[k] > 0);
  }
  addButton(BTN_RECOUNT, 60, 185, 200, 45, TFT_DARKCYAN, "RECOUNT");
}

void uiShowMoving() {  // X4
  clearBody();
  text("Delivering to", SCR_W / 2, 80, 4, TFT_WHITE);
  text("Bed " + String(bed) + "  " + BED_NAME[bed - 1], SCR_W / 2, 115, 4, TFT_CYAN);
  if (blocked) text("Path blocked - waiting", SCR_W / 2, 170, 4, TFT_ORANGE);
}

void uiShowArrived() {  // X5
  clearBody();
  text("Hello, " + String(BED_NAME[bed - 1]), SCR_W / 2, 55, 4, TFT_WHITE);
  text("Please take the pills", SCR_W / 2, 90, 4, TFT_WHITE);
  text("from SLOT " + String(bed), SCR_W / 2, 122, 4, TFT_YELLOW);
  if (reminders > 0) text("Pills are still on the tray", SCR_W / 2, 150, 2, TFT_ORANGE);
  addButton(BTN_TAKEN, 40, 165, 240, 65, TFT_DARKGREEN, "TAKEN");
}

void uiShowAlarm() {  // X7
  tft.fillRect(0, BAR_H, SCR_W, SCR_H - BAR_H, TFT_RED);
  buttonCount = 0;
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_RED);
  tft.drawString("ATTENTION", SCR_W / 2, 65, 4);
  tft.drawString(alarmReason, SCR_W / 2, 105, 4);
  tft.drawString("Caregiver notified", SCR_W / 2, 133, 2);
  if (!away && bed > 0) tft.drawString("Bring the robot back by hand", SCR_W / 2, 150, 2);
  addButton(BTN_HANDLED, 60, 165, 200, 55, TFT_BLACK, "HANDLED");
}

void uiShowReturning() {  // X8
  clearBody();
  text(verdict == V_OK ? "Thank you!" : "", SCR_W / 2, 90, 4, TFT_GREEN);
  text("Returning to station...", SCR_W / 2, 130, 4, TFT_WHITE);
}

// ---------------- 觸控：按下再放開才算一次 ----------------
int uiPollButton() {
  uint16_t tx, ty;
  if (!tft.getTouch(&tx, &ty)) {
    touchHeld = false;
    return BTN_NONE;
  }
  if (touchHeld) return BTN_NONE;
  touchHeld = true;
  for (int i = 0; i < buttonCount; i++) {
    const Button &b = buttons[i];
    if (b.enabled && tx >= b.x && tx < b.x + b.w && ty >= b.y && ty < b.y + b.h) return b.id;
  }
  return BTN_NONE;
}

// ---------------- 蜂鳴器與 LED ----------------
void beep(int freq, int ms) { tone(BUZZER_PIN, freq, ms); }
void setLeds(bool green, bool red) {
  digitalWrite(LED_GREEN, green ? HIGH : LOW);
  digitalWrite(LED_RED, red ? HIGH : LOW);
}

void uiInit() {
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  setLeds(false, false);
  Serial.println("# [A3] LCD init...");
  tft.init();
  Serial.println("# [A3] LCD init done");
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  bool hasCal = false;
  for (int i = 0; i < 5; i++) if (TOUCH_CAL[i]) hasCal = true;
  if (!hasCal) {  // 三點校正，結果印出來給你填回 A3State.h
    text("Touch the corners to calibrate", SCR_W / 2, SCR_H / 2, 2, TFT_WHITE);
    tft.calibrateTouch(TOUCH_CAL, TFT_MAGENTA, TFT_BLACK, 15);
    Serial.printf("# [A3] TOUCH_CAL = {%u, %u, %u, %u, %u};  <- copy into A3State.h\n",
                  TOUCH_CAL[0], TOUCH_CAL[1], TOUCH_CAL[2], TOUCH_CAL[3], TOUCH_CAL[4]);
    tft.fillScreen(TFT_BLACK);
  }
  tft.setTouch(TOUCH_CAL);
  uiDrawStatus();
}
