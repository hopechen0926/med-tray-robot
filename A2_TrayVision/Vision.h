/*
  Vision.h —— A2 托盤視覺確認：影像處理（Datapath）
  ---------------------------------------------------------------
  延伸自第 12 週 CoinLab 的「灰階 → 二值化 → 補洞 → BLOB」流程，
  改成「每一格（ROI）分開找底色、分開計數」。

  這個檔案只用到標準 C/C++，不依賴 Arduino，
  所以也可以在電腦上用 g++ 編譯做單元測試（見 test/ 資料夾）。

  函式對應 A2 的 IDEF0：
    A22 影像前處理：preprocess()  = 灰階 + 分格二值化 + 補洞
    A23 分格 BLOB 計數：countBlobs()
*/
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

namespace vision {

const int W = 160, H = 120, N = W * H;  // OV7725 QQVGA / CoinLab 相同尺寸
const int MAX_ROI = 3;                  // 藥盤格數
const int MAX_BLOBS = 64;               // 最多記錄幾塊（給除錯網頁畫框）

// 一格的範圍（含邊界），座標單位是像素
struct Roi {
  int16_t x0, y0, x1, y1;
};

// 可調參數：網頁滑桿或程式常數設定
struct Params {
  uint8_t threshold;  // 和該格底色的亮度差超過多少才算藥丸（CoinLab 的門檻）
  int32_t minArea;    // 面積小於這個值的視為雜點
  int32_t pillArea;   // 單顆藥丸的大約面積；> 0 時用面積估算黏在一起的顆數，0 = 一塊算一顆
};

struct Blob {
  int16_t x0, y0, x1, y1;  // 邊界框
  int32_t area;            // 面積（像素數）
  int32_t sx, sy;          // 座標總和，用來算質心
  int8_t roi;              // 質心落在哪一格；-1 = 不在任何格內
  uint8_t pills;           // 這一塊估算為幾顆
  bool keep;               // 是否計入
};

struct Result {
  int counts[MAX_ROI];     // 每一格的藥丸數
  uint8_t paper[MAX_ROI];  // 每一格估出來的底色亮度（除錯用）
  int found;               // 找到幾塊（含不計入的）
  int nBlobs;              // blobs[] 實際存了幾筆
  Blob blobs[MAX_BLOBS];
};

// ---- 工作緩衝區（約 96 KB）----
static uint8_t gray[N];   // 灰階：0 黑 ~ 255 白
static uint8_t bin[N];    // 二值：255 = 藥丸，0 = 背景
static uint8_t seen[N];   // 標記處理過的像素；形態學運算也拿來當暫存
static uint16_t todo[N];  // BFS 佇列

// ---------------------------------------------------------------
//  A22-1 灰階：0.30 紅 + 0.59 綠 + 0.11 藍（與 CoinLab 相同的整數算法）
// ---------------------------------------------------------------
inline uint8_t toGray(uint16_t pixel) {
  uint8_t r = ((pixel >> 11) & 0x1F) << 3;
  uint8_t g = ((pixel >> 5) & 0x3F) << 2;
  uint8_t b = (pixel & 0x1F) << 3;
  return (r * 77 + g * 150 + b * 29) >> 8;
}

// frame：RGB565，每像素 2 Bytes。highByteFirst = true 表示高位元組在前（CoinLab 的格式）
inline void toGrayImage(const uint8_t *frame, bool highByteFirst) {
  for (int i = 0; i < N; i++) {
    uint8_t a = frame[2 * i], b = frame[2 * i + 1];
    uint16_t pixel = highByteFirst ? (uint16_t)((a << 8) | b) : (uint16_t)((b << 8) | a);
    gray[i] = toGray(pixel);
  }
}

// ---------------------------------------------------------------
//  A22-2 分格二值化：每一格各自取灰階中位數當底色
//  （藥盤底色佔每格的大部分，所以中位數就是底色）
// ---------------------------------------------------------------
inline uint8_t roiMedian(const Roi &r) {
  uint32_t hist[256] = {0};
  uint32_t n = 0;
  for (int y = r.y0; y <= r.y1; y++)
    for (int x = r.x0; x <= r.x1; x++) { hist[gray[y * W + x]]++; n++; }
  uint32_t cum = 0;
  for (int v = 0; v < 256; v++) {
    cum += hist[v];
    if (cum * 2 >= n) return (uint8_t)v;
  }
  return 255;
}

inline void binarizeRois(const Roi *rois, int nRoi, uint8_t threshold, Result &res) {
  memset(bin, 0, N);  // 格子外面一律當背景
  for (int k = 0; k < nRoi; k++) {
    const Roi &r = rois[k];
    uint8_t paper = roiMedian(r);
    res.paper[k] = paper;
    for (int y = r.y0; y <= r.y1; y++)
      for (int x = r.x0; x <= r.x1; x++) {
        int i = y * W + x;
        bin[i] = (abs((int)gray[i] - (int)paper) > threshold) ? 255 : 0;
      }
  }
}

// ---------------------------------------------------------------
//  A22-3 補洞：膨脹 → 補洞 → 侵蝕（閉運算），與 CoinLab 相同
// ---------------------------------------------------------------
inline void dilate3x3() {
  memcpy(seen, bin, N);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      uint8_t v = 0;
      for (int dy = -1; dy <= 1 && !v; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int nx = x + dx, ny = y + dy;
          if (nx >= 0 && ny >= 0 && nx < W && ny < H && seen[ny * W + nx]) { v = 255; break; }
        }
      bin[y * W + x] = v;
    }
}

inline void erode3x3() {
  memcpy(seen, bin, N);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      uint8_t v = 255;
      for (int dy = -1; dy <= 1 && v; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int nx = x + dx, ny = y + dy;
          if (nx >= 0 && ny >= 0 && nx < W && ny < H && !seen[ny * W + nx]) { v = 0; break; }
        }
      bin[y * W + x] = v;
    }
}

// 從畫面邊緣往內走得到的背景才是真背景；走不到的背景（被藥丸包住）就是洞，補成藥丸
inline void fillHoles() {
  memset(seen, 0, N);
  int head = 0, tail = 0;
  for (int p = 0; p < N; p++) {
    int x = p % W, y = p / W;
    bool edge = (x == 0 || y == 0 || x == W - 1 || y == H - 1);
    if (edge && !bin[p]) { seen[p] = 1; todo[tail++] = p; }
  }
  while (head < tail) {
    int p = todo[head++];
    int x = p % W, y = p / W;
    const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (int k = 0; k < 4; k++) {
      int nx = x + nb[k][0], ny = y + nb[k][1];
      if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
      int q = ny * W + nx;
      if (!bin[q] && !seen[q]) { seen[q] = 1; todo[tail++] = q; }
    }
  }
  for (int p = 0; p < N; p++)
    if (!bin[p] && !seen[p]) bin[p] = 255;
}

// A22 影像前處理 = 灰階 + 分格二值化 + 補洞
inline void preprocess(const uint8_t *frame, bool highByteFirst,
                       const Roi *rois, int nRoi, const Params &prm, Result &res) {
  toGrayImage(frame, highByteFirst);
  binarizeRois(rois, nRoi, prm.threshold, res);
  dilate3x3();
  fillHoles();
  erode3x3();
}

// ---------------------------------------------------------------
//  A23 分格 BLOB 計數
// ---------------------------------------------------------------
// 從 start 出發，用 8 鄰域 BFS 把相連的藥丸像素圈成一塊
inline Blob growBlob(int start) {
  Blob b;
  b.x0 = W; b.y0 = H; b.x1 = -1; b.y1 = -1;
  b.area = 0; b.sx = 0; b.sy = 0; b.roi = -1; b.pills = 0; b.keep = false;
  int head = 0, tail = 0;
  todo[tail++] = start;
  seen[start] = 1;
  while (head < tail) {
    int p = todo[head++];
    int x = p % W, y = p / W;
    b.area++; b.sx += x; b.sy += y;
    if (x < b.x0) b.x0 = x;
    if (x > b.x1) b.x1 = x;
    if (y < b.y0) b.y0 = y;
    if (y > b.y1) b.y1 = y;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        int nx = x + dx, ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
        int q = ny * W + nx;
        if (bin[q] && !seen[q]) { seen[q] = 1; todo[tail++] = q; }
      }
  }
  return b;
}

// 質心落在哪一格
inline int roiOf(const Roi *rois, int nRoi, int cx, int cy) {
  for (int k = 0; k < nRoi; k++)
    if (cx >= rois[k].x0 && cx <= rois[k].x1 && cy >= rois[k].y0 && cy <= rois[k].y1) return k;
  return -1;
}

// 一塊估算成幾顆：沒設 pillArea 就一塊算一顆；有設就用面積四捨五入
inline uint8_t estimatePills(int32_t area, int32_t pillArea) {
  if (pillArea <= 0) return 1;
  int32_t n = (area + pillArea / 2) / pillArea;
  if (n < 1) n = 1;
  if (n > 9) n = 9;
  return (uint8_t)n;
}

inline void countBlobs(const Roi *rois, int nRoi, const Params &prm, Result &res) {
  for (int k = 0; k < MAX_ROI; k++) res.counts[k] = 0;
  res.found = 0;
  res.nBlobs = 0;
  memset(seen, 0, N);
  for (int i = 0; i < N; i++) {
    if (!bin[i] || seen[i]) continue;
    Blob b = growBlob(i);
    res.found++;
    int cx = b.sx / b.area, cy = b.sy / b.area;
    b.roi = (int8_t)roiOf(rois, nRoi, cx, cy);
    bool touchesWall = false;  // 碰到格子邊緣：通常是格子隔板的陰影，不算
    if (b.roi >= 0) {
      const Roi &r = rois[b.roi];
      touchesWall = (b.x0 <= r.x0 || b.y0 <= r.y0 || b.x1 >= r.x1 || b.y1 >= r.y1);
    }
    b.keep = (b.roi >= 0) && !touchesWall && (b.area >= prm.minArea);
    if (b.keep) {
      b.pills = estimatePills(b.area, prm.pillArea);
      res.counts[b.roi] += b.pills;
    }
    if (res.nBlobs < MAX_BLOBS) res.blobs[res.nBlobs++] = b;
  }
}

}  // namespace vision
