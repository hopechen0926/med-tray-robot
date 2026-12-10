// 電腦模擬用的假 UI：不畫畫面，只記下目前畫面名稱；按鈕由測試程式排隊送入
#pragma once
#include <deque>
#include <string>

namespace sim {
std::string screen = "";
std::deque<int> presses;  // 測試程式按的按鈕
int beeps = 0;
bool green = false, red = false;
}  // namespace sim

static void show(const char *name) {
  sim::screen = name;
  ::printf("%7.2fs [LCD] %s\n", simNowMs / 1000.0, name);
}
void uiDrawStatus() {}
void uiShowIdle() { show("IDLE"); }
void uiShowCounting() { show("COUNTING"); }
void uiShowSelect() {
  char b[64];
  snprintf(b, sizeof b, "SELECT base=%d,%d,%d", baseCounts[0], baseCounts[1], baseCounts[2]);
  show(b);
}
void uiShowMoving() { show(blocked ? "MOVING (blocked)" : "MOVING"); }
void uiShowArrived() { show(reminders ? "ARRIVED (reminder)" : "ARRIVED"); }
void uiShowAlarm() {
  std::string t = "ALARM " + alarmReason.s + (!away && bed > 0 ? " / bring back by hand" : "");
  sim::screen = "ALARM " + alarmReason.s;
  ::printf("%7.2fs [LCD] %s\n", simNowMs / 1000.0, t.c_str());
}
void uiShowReturning() { show("RETURNING"); }
int uiPollButton() {
  if (sim::presses.empty()) return BTN_NONE;
  int b = sim::presses.front();
  sim::presses.pop_front();
  return b;
}
void beep(int, int) { sim::beeps++; }
void setLeds(bool g, bool r) { sim::green = g; sim::red = r; }
void uiInit() {}
