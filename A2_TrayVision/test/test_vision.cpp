// 電腦上的單元測試：g++ -O2 -std=c++11 test_vision.cpp -o t && ./t
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include "../Vision.h"
using namespace vision;

static uint8_t frame[N * 2];
static int img[N];

static void put565(int i, int g) {
  if (g < 0) g = 0; if (g > 255) g = 255;
  uint16_t v = ((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3);
  frame[2 * i] = v >> 8; frame[2 * i + 1] = v & 255;
}
static void circle(double cx, double cy, double r, int g) {
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
    if (std::hypot(x + .5 - cx, y + .5 - cy) <= r) img[y * W + x] = g;
}
static void render(unsigned seed) {
  srand(seed);
  for (int i = 0; i < N; i++) {
    int x = i % W, y = i / W;
    img[i] = 225 - (x + y) / 10;  // 白底，右下稍暗
  }
  for (int y = 0; y < H; y++) for (int x : {53, 54, 104, 105}) img[y * W + x] = 90;  // 隔板
}
static void finish() {
  for (int i = 0; i < N; i++) put565(i, img[i] + (rand() % 13) - 6);
}

static Roi R[3] = {{4, 8, 51, 111}, {57, 8, 102, 111}, {107, 8, 155, 111}};

static int run(const char *name, int e0, int e1, int e2, Params p) {
  Result res;
  preprocess(frame, true, R, 3, p, res);
  countBlobs(R, 3, p, res);
  bool ok = res.counts[0] == e0 && res.counts[1] == e1 && res.counts[2] == e2;
  printf("%-28s got %d,%d,%d  expect %d,%d,%d  paper %d,%d,%d  found %d  %s\n", name,
         res.counts[0], res.counts[1], res.counts[2], e0, e1, e2,
         res.paper[0], res.paper[1], res.paper[2], res.found, ok ? "OK" : "FAIL");
  return ok ? 0 : 1;
}

int main() {
  int fail = 0;
  Params p = {30, 20, 0};

  render(1);                                   // 每格 2、3、1 顆，分開擺
  circle(20, 30, 5, 60); circle(35, 80, 5, 60);
  circle(70, 25, 5, 60); circle(88, 60, 5, 60); circle(75, 95, 5, 60);
  circle(130, 55, 5, 60);
  finish(); fail += run("base 2/3/1", 2, 3, 1, p);

  render(2);                                   // 第 1 格取走
  circle(70, 25, 5, 60); circle(88, 60, 5, 60); circle(75, 95, 5, 60);
  circle(130, 55, 5, 60);
  finish(); fail += run("slot0 taken", 0, 3, 1, p);

  render(3);                                   // 雜點（半徑 1）不該被算
  circle(20, 30, 5, 60); circle(40, 60, 1, 60); circle(120, 100, 1.2, 60);
  finish(); fail += run("specks ignored", 1, 0, 0, p);

  render(4);                                   // 兩顆黏在一起：不估面積算 1，估面積算 2
  circle(25, 50, 5, 60); circle(34, 50, 5, 60);
  finish(); fail += run("touching, pillArea=0", 1, 0, 0, p);
  Params p2 = {30, 20, 80};                    // 半徑 5 的圓約 80 像素
  fail += run("touching, pillArea=80", 2, 0, 0, p2);

  render(5);                                   // 白色藥丸在白底：比底色亮也要算（絕對值）
  for (int i = 0; i < N; i++) img[i] -= 60;    // 底色變灰
  circle(130, 40, 5, 250); circle(140, 85, 5, 250);
  finish(); fail += run("bright pills on grey", 0, 0, 2, p);

  printf(fail ? "\n%d test(s) FAILED\n" : "\nall tests passed\n", fail);
  return fail;
}
