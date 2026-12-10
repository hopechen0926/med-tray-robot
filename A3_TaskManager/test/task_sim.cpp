// A3 任務流程模擬：假的 A1、A2 依協定回覆，測試程式代替護理師／長者按按鈕
// 編譯：g++ -std=c++17 -I. -o task_sim task_sim.cpp && ./task_sim
#define A3_HOST_SIM
#define LINKS_ON_USB 0
#include "Arduino.h"
#include <vector>

unsigned long simNowMs = 0;
Stream Serial{{}, {}, "A3"};
Stream Serial1{{}, {}, "A3->A1", "", false};
Stream Serial2{{}, {}, "A3->A2", "", false};

#include "../A3_TaskManager.ino"

// ---------------- 假的 A1、A2 ----------------
namespace fake {
bool a1Alive = true, a2Alive = true;
bool goFails = false;        // A1 走到一半回報 ERR,TIMEOUT
bool goBlocked = false;      // A1 途中受阻 1 秒
bool backFails = false;      // A1 回程失敗（ERR,NO_ROUTE）
int tray[3] = {2, 3, 1};     // 藥盤上每格的藥丸數
struct Reply { unsigned long at; Stream *port; std::string line; };
std::vector<Reply> pending;

void later(unsigned long dt, Stream *p, const std::string &l) { pending.push_back({simNowMs + dt, p, l}); }
std::string counts(const char *tag) {
  char b[48];
  snprintf(b, sizeof b, "%s,%d,%d,%d", tag, tray[0], tray[1], tray[2]);
  return b;
}

void tick() {
  std::string l;
  while (Serial1.pop(l)) {  // A3 送給 A1 的
    if (!a1Alive) continue;
    if (l != "PING") ::printf("%7.2fs [A3->A1] %s\n", simNowMs / 1000.0, l.c_str());
    if (l == "PING") later(5, &Serial1, "PONG");
    else if (l.rfind("GO,", 0) == 0) {
      if (goFails) { later(2000, &Serial1, "ERR,TIMEOUT"); continue; }
      if (goBlocked) { later(1000, &Serial1, "BLOCKED"); later(2000, &Serial1, "RESUMED"); }
      later(3000, &Serial1, "ARRIVED," + l.substr(3));
    } else if (l == "BACK") later(backFails ? 50 : 3000, &Serial1, backFails ? "ERR,NO_ROUTE" : "HOME");
  }
  while (Serial2.pop(l)) {  // A3 送給 A2 的
    if (!a2Alive) continue;
    if (l != "PING") ::printf("%7.2fs [A3->A2] %s\n", simNowMs / 1000.0, l.c_str());
    if (l == "PING") later(5, &Serial2, "PONG");
    else if (l == "BASE") later(300, &Serial2, counts("BASE"));
    else if (l == "CHECK") later(300, &Serial2, counts("CHECK"));
  }
  for (size_t i = 0; i < pending.size();) {
    if (pending[i].at <= simNowMs) {
      ::printf("%7.2fs [%s] %s\n", simNowMs / 1000.0, pending[i].port == &Serial1 ? "A1->A3" : "A2->A3",
               pending[i].line.c_str());
      pending[i].port->feed(pending[i].line + "\n");
      pending.erase(pending.begin() + i);
    } else i++;
  }
}
}  // namespace fake

// ---------------- 測試工具 ----------------
int failures = 0;
void step() { fake::tick(); loop(); simNowMs += 10; }
void runFor(double sec) { unsigned long end = simNowMs + (unsigned long)(sec * 1000); while (simNowMs < end) step(); }
bool waitExact(const std::string &name, double sec) {
  unsigned long end = simNowMs + (unsigned long)(sec * 1000);
  while (simNowMs < end) { step(); if (sim::screen == name) return true; }
  return false;
}
bool waitScreen(const std::string &prefix, double sec) {
  unsigned long end = simNowMs + (unsigned long)(sec * 1000);
  while (simNowMs < end) { step(); if (sim::screen.rfind(prefix, 0) == 0) return true; }
  return false;
}
void expect(bool ok, const char *what) {
  ::printf("    %s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}
void press(int b) { sim::presses.push_back(b); }
void title(const char *t) { ::printf("\n=== %s ===\n", t); }
void resetTray() { fake::tray[0] = 2; fake::tray[1] = 3; fake::tray[2] = 1; }

int main() {
  setup();
  expect(waitScreen("IDLE", 3), "開機後進入待命畫面");
  runFor(1.5);
  expect(a1Online && a2Online, "心跳：A1、A2 都在線");

  title("1. 正常送藥：第 2 床，長者拿走第 2 格");
  press(BTN_LOADED);
  expect(waitScreen("SELECT", 2), "LOADED -> 記錄基準 -> 選擇床位");
  expect(baseCounts[0] == 2 && baseCounts[1] == 3 && baseCounts[2] == 1, "基準 = 2,3,1");
  press(BTN_BED2);
  expect(waitScreen("MOVING", 1), "按 Bed 2 -> 移動中");
  expect(waitScreen("ARRIVED", 5), "收到 ARRIVED -> 等待簽收");
  fake::tray[1] = 0;
  press(BTN_TAKEN);
  expect(waitScreen("RETURNING", 2), "驗證正確 -> 返回");
  expect(waitScreen("IDLE", 5), "收到 HOME -> 回到待命");
  expect(logCount == 1 && missionLog[0].bed == 2 && missionLog[0].result == "OK", "紀錄：第 2 床 OK");

  title("2. 藥沒拿：提醒兩次後通報");
  resetTray();
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED1);
  waitScreen("ARRIVED", 5);
  press(BTN_TAKEN);
  expect(waitScreen("ARRIVED (reminder)", 2), "第 1 次：藥還在 -> 再提醒");
  runFor(0.5);
  press(BTN_TAKEN);
  expect(waitScreen("ARRIVED (reminder)", 2) && reminders == 2, "第 2 次：再提醒");
  runFor(0.5);
  press(BTN_TAKEN);
  expect(waitScreen("ALARM PILLS NOT TAKEN", 2), "第 3 次 -> 通報 PILLS NOT TAKEN");
  expect(sim::red, "紅燈亮");
  int b0 = sim::beeps;
  runFor(6.5);
  expect(sim::beeps - b0 == 2, "通報中每 3 秒響一次");
  press(BTN_HANDLED);
  expect(waitScreen("RETURNING", 1), "HANDLED -> 車子返回");
  expect(waitScreen("IDLE", 5), "HOME -> 待命");

  title("3. 拿錯格：送第 3 床，卻拿了第 2 格");
  resetTray();
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED3);
  waitScreen("ARRIVED", 5);
  fake::tray[1] = 1;
  press(BTN_TAKEN);
  expect(waitScreen("ALARM WRONG SLOT", 2), "通報 WRONG SLOT");
  press(BTN_HANDLED);
  waitScreen("IDLE", 6);

  title("4. 長者 120 秒沒有回應");
  resetTray();
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED1);
  waitScreen("ARRIVED", 5);
  int b1 = sim::beeps;
  expect(waitScreen("ALARM NO RESPONSE", 125), "120 秒後通報 NO RESPONSE");
  expect(sim::beeps - b1 >= 12, "等待期間每 10 秒提醒一次");
  press(BTN_HANDLED);
  waitScreen("IDLE", 6);

  title("5. 途中受阻");
  resetTray();
  fake::goBlocked = true;
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED1);
  expect(waitScreen("MOVING (blocked)", 3), "顯示受阻");
  expect(waitExact("MOVING", 3) && !blocked, "RESUMED 後恢復");
  expect(waitScreen("ARRIVED", 3), "仍然抵達");
  fake::goBlocked = false;
  fake::tray[0] = 0;
  press(BTN_TAKEN);
  waitScreen("IDLE", 8);

  title("6. A1 途中出錯（ERR,TIMEOUT）");
  resetTray();
  fake::goFails = true;
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED2);
  expect(waitScreen("ALARM A1 TIMEOUT", 4), "通報 A1 TIMEOUT");
  expect(!away, "提示人工帶回");
  press(BTN_HANDLED);
  expect(waitScreen("IDLE", 1), "HANDLED -> 直接回待命（不送 BACK）");
  fake::goFails = false;

  title("7. RECOUNT");
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  fake::tray[2] = 4;
  press(BTN_RECOUNT);
  expect(waitScreen("COUNTING", 1) && waitScreen("SELECT", 2) && baseCounts[2] == 4, "重新數 -> 基準更新為 2,3,4");
  // 回到待命：選床後讓 A1 失敗最快
  fake::goFails = true;
  press(BTN_BED1);
  waitScreen("ALARM", 4);
  press(BTN_HANDLED);
  waitScreen("IDLE", 1);
  fake::goFails = false;

  title("8. A2 斷線");
  fake::a2Alive = false;
  runFor(3.5);
  expect(!a2Online, "3 秒沒有 PONG -> A2 離線");
  press(BTN_LOADED);
  expect(waitScreen("ALARM A2 OFFLINE", 1), "按 LOADED -> 通報 A2 OFFLINE");
  press(BTN_HANDLED);
  expect(waitScreen("IDLE", 1), "HANDLED -> 待命");
  fake::a2Alive = true;
  runFor(1.5);
  expect(a2Online, "A2 恢復後重新上線");

  title("9. 到床邊後 A2 沒回 CHECK");
  resetTray();
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED1);
  waitScreen("ARRIVED", 5);
  fake::a2Alive = false;
  press(BTN_TAKEN);
  expect(waitScreen("ALARM A2 NO REPLY", 6), "通報 A2 NO REPLY");
  fake::a2Alive = true;
  press(BTN_HANDLED);
  expect(waitScreen("IDLE", 6), "車子返回後待命");

  title("10. 回程失敗（A1 回 ERR,NO_ROUTE）");
  resetTray();
  fake::backFails = true;
  press(BTN_LOADED);
  waitScreen("SELECT", 2);
  press(BTN_BED3);
  waitScreen("ARRIVED", 5);
  fake::tray[2] = 0;
  press(BTN_TAKEN);
  expect(waitScreen("RETURNING", 2), "驗證正確 -> 返回");
  expect(waitScreen("ALARM RETURN FAILED", 2), "通報 RETURN FAILED");
  expect(!away, "提示人工帶回");
  press(BTN_HANDLED);
  expect(waitScreen("IDLE", 1), "HANDLED -> 待命");
  expect(missionLog[(logCount - 1) % 10].result == "RETURN FAILED", "紀錄 RETURN FAILED");
  fake::backFails = false;

  ::printf("\n%s (%d failures), %d missions logged\n", failures ? "SOME CHECKS FAILED" : "all checks passed",
           failures, logCount);
  return failures ? 1 : 0;
}
