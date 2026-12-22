/*
  A1 Grafcet 軟體模擬（在電腦上跑，不需要開發板）
  在 test/ 資料夾：g++ -std=c++17 -I. nav_sim.cpp -o sim && ./sim
  用簡單的運動模型模擬車子，驗證：去程到床邊、途中障礙物暫停與繼續、返回護理站、STOP。
*/
#define A1_HOST_SIM
#include "Arduino.h"
unsigned long simNowMs = 0;
Stream Serial{{}, {}, "A1"};
#include "../A1_Navigation.ino"

static int stepNow() {
  int xs[9] = {X0, X1, X2, X3, X4, X5, X6, X7, X8};
  for (int k = 0; k < 9; k++) if (xs[k]) return k;
  return -1;
}
// 每 10 ms 跑一次 loop()，直到收到 expect 開頭的回覆或超時
static bool runUntil(const char *expect, double maxSec) {
  unsigned long end = simNowMs + (unsigned long)(maxSec * 1000);
  while (simNowMs < end) {
    simNowMs += 10;
    loop();
    std::string line;
    while (Serial.pop(line))
      if (line.rfind(expect, 0) == 0) return true;
  }
  return false;
}
static void pose(const char *tag) {
  printf("        %s: pose x=%.0f y=%.0f heading=%.0f°  tof=%d cm\n", tag, sim::x, sim::y, sim::theta, tofCm);
}
static int fails = 0;
static void check(bool ok, const char *what) { printf("    %s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

int main() {
  setup();
  runUntil("# [A1] ready", 2);
  pose("start");

  puts("\n== 1. GO,1：照 ROUTE_BED1 走（Demo 版只直行 100 cm；原版再右轉 90°、直行到牆 15 cm）；途中 3 秒時有人擋路 2 秒");
  Serial.feed("GO,1\n");
  runUntil("#zzz", 3);                          // 先讓它走 3 秒
  sim::obstacleUntil = simNowMs + 2000;         // 接著有人擋在車前 2 秒
  bool blocked = runUntil("BLOCKED", 1);
  check(blocked, "遇到障礙物回報 BLOCKED");
  bool resumed = runUntil("RESUMED", 5);
  check(resumed, "障礙物移開後回報 RESUMED");
  bool arrived = runUntil("ARRIVED,1", 30);
  check(arrived, "到達床邊回報 ARRIVED,1");
  pose("arrived");
  if (ROUTE_BED1[ROUTE_LEN[0] - 1].type == 'W')  // 路線最後一段是「直行到牆」才檢查
    check(std::abs(sim::y - (sim::ROOM_H - 15)) < 4, "停在牆前約 15 cm");
  check(std::abs(sim::x - 140) < 8, "第一段約走了 100 cm（x≈140）");
  printf("        record:"); for (int i = 0; i < recordLen; i++) printf(" %c%d", record[i].type, record[i].value); puts("");

  puts("\n== 2. BACK：轉 180° → 反向走回 → 再轉 180°");
  Serial.feed("BACK\n");
  bool home = runUntil("HOME", 40);
  check(home, "回到護理站回報 HOME");
  pose("home");
  check(std::hypot(sim::x - 40, sim::y - 40) < 12, "回到出發點附近（誤差 < 12 cm）");
  double h = fmod(fmod(sim::theta, 360) + 360, 360);
  check(h < 10 || h > 350, "車頭方向回到出發時的方向（±10°）");

  puts("\n== 3. GO,9：床號錯誤");
  Serial.feed("GO,9\n");
  check(runUntil("ERR,BAD_BED", 1), "回報 ERR,BAD_BED");

  puts("\n== 4. GO,2 途中 STOP");
  Serial.feed("GO,2\n");
  runUntil("#zzz", 1.5);
  Serial.feed("STOP\n");
  check(runUntil("ERR,STOPPED", 1), "回報 ERR,STOPPED 並停車");
  runUntil("#zzz", 0.3);
  check(sim::vL == 0 && sim::vR == 0 && stepNow() == 1, "馬達停止並回到 X1 待命");
  Serial.feed("BACK\n");
  check(runUntil("ERR,NO_ROUTE", 1), "中斷後不能自動返回：ERR,NO_ROUTE");

  puts("\n== 5. PING");
  Serial.feed("PING\n");
  check(runUntil("PONG", 0.1), "回覆 PONG");

  printf(fails ? "\n%d check(s) FAILED\n" : "\nall checks passed\n", fails);
  return fails;
}
