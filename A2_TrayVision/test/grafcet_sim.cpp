/*
  A2 Grafcet 軟體模擬（在電腦上跑，不需要開發板）
  編譯與執行（在 test/ 資料夾）：
    g++ -std=c++17 -I. grafcet_sim.cpp -o sim && ./sim
  用途：驗證 grafcet0() 的狀態轉移，可放進報告的「軟體模擬」一節。
*/
#define A2_HOST_SIM
#include "../A2_TrayVision.ino"

// 產生一張白底照片，三格各放 a、b、c 顆深色藥丸，當作「手機上傳的照片」
static void makeFrame(int a, int b, int c) {
  auto px = [](int i, int g) {
    uint16_t v = ((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3);
    frame[2 * i] = v >> 8; frame[2 * i + 1] = v & 255;
  };
  for (int i = 0; i < vision::N; i++) px(i, 220);
  int n[3] = {a, b, c};
  for (int k = 0; k < 3; k++)
    for (int j = 0; j < n[k]; j++) {
      int cx = (ROIS[k].x0 + ROIS[k].x1) / 2, cy = 20 + j * 22;
      for (int y = cy - 5; y <= cy + 5; y++)
        for (int x = cx - 5; x <= cx + 5; x++)
          if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= 25) px(y * vision::W + x, 60);
    }
  hasUploadedFrame = true;
}

static int stepNow() {
  int xs[8] = {X0, X1, X2, X3, X4, X5, X6, X7};
  for (int k = 0; k < 8; k++) if (xs[k]) return k;
  return -1;
}

// 跑 n 次 loop()，每次步驟改變就印出來
static void run(int n) {
  int prev = -1;
  for (int i = 0; i < n; i++) {
    loop();
    int s = stepNow();
    if (s != prev) { printf("    step -> X%d\n", s); prev = s; }
  }
}

int main() {
  setup();
  puts("== 1. 開機"); run(3);
  puts("== 2. 沒有照片時送 BASE：應重試 3 次後回報 ERR"); Serial.feed("BASE\n"); run(10);
  puts("== 3. 照片 2/3/1 顆，送 BASE"); makeFrame(2, 3, 1); Serial.feed("BASE\n"); run(10);
  puts("== 4. 第 1 格被拿走，送 CHECK"); makeFrame(0, 3, 1); Serial.feed("CHECK\n"); run(10);
  puts("== 5. 心跳 PING"); Serial.feed("PING\n"); run(5);
  printf("baseCounts = %d,%d,%d\n", baseCounts[0], baseCounts[1], baseCounts[2]);
  return 0;
}
