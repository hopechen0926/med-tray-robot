/*
  A2State.h —— A2 的設定與共用變數
  ---------------------------------------------------------------
  ★ 需要依實際情況修改的地方都集中在這個檔案的「設定」區。
*/
#pragma once
#include <Arduino.h>
#include "Vision.h"

// =====================================================================
//  設定
// =====================================================================

// 影像來源：1 = 手機拍照上傳（相機到貨前用，和 CoinLab 一樣）；0 = OV7725
#define IMAGE_SOURCE_PHONE 0

// 指令來源：0 = USB Serial Monitor（自己測試）；1 = 接 A3 的 UART（整合時）
#define A3_LINK_UART 1
const int A3_LINK_RX = 1;    // A2 收（接 A3 的 TX GPIO7）；18 已被占用，改用 GPIO1。避開 GPIO4~17（相機）、19/20（USB）
const int A3_LINK_TX = 21;   // ★ 待確認：A2 送（接 A3 的 RX）
const uint32_t LINK_BAUD = 115200;

// 補光 LED 腳位；-1 = 沒接
const int LIGHT_PIN = -1;

// 除錯網頁：手機連上 A2 的 Wi-Fi，打開 http://192.168.4.1
#define DEBUG_WEB 1
const char *WIFI_NAME = "A2-Tray";     // ★ 建議加組別，例如 "A2-Tray-G05"
const char *WIFI_PASS = "12345678";    // 至少 8 個字元

// 藥盤三格在畫面中的範圍（x0, y0, x1, y1，含邊界）。
// ★ 相機架好後，用除錯網頁看藍框有沒有對準格子，再回來改這裡。
vision::Roi ROIS[vision::MAX_ROI] = {
  {4, 8, 51, 111},
  {57, 8, 102, 111},
  {107, 8, 155, 111},
};
const int ROI_COUNT = 3;

// 影像處理參數（網頁滑桿可以即時調整）
vision::Params params = {
  17,   // threshold：和底色差多少才算藥丸（12/21 木頭桌面實測）
  17,   // minArea：小於這個面積當雜點（藥丸約 44~77 像素）
  0,    // pillArea：單顆藥丸面積；0 = 一塊算一顆
};

// RGB565 位元組順序：CoinLab 網頁送來的是高位元組在前。
// ★ 換成 OV7725 後若顏色、灰階怪怪的，把它改成 false 試試。
bool FRAME_HIGH_BYTE_FIRST = true;

const int MAX_RETRY = 3;    // 拍照失敗最多重試幾次

// =====================================================================
//  共用變數（Grafcet 狀態、轉移條件、資料）
// =====================================================================

// Grafcet0 的步驟（Step）。1 = 目前在這一步
int X0 = 0;  // 初始化
int X1 = 0;  // 待命，等待指令
int X2 = 0;  // 擷取影像
int X3 = 0;  // 影像前處理
int X4 = 0;  // 分格 BLOB 計數
int X5 = 0;  // 回報結果
int X6 = 0;  // 回報錯誤
int X7 = 0;  // 回覆心跳 PONG

// 指令代碼（不用 enum，避免 Arduino 自動產生函式原型時出錯）
const int CMD_NONE = 0, CMD_BASE = 1, CMD_CHECK = 2, CMD_PING = 3;
const int MODE_BASE = 1, MODE_CHECK = 2;

// 轉移條件與內部變數
bool initDone = false;    // X0 → X1
int cmd = CMD_NONE;       // X1 收到的指令
int webCmd = CMD_NONE;    // 除錯網頁按鈕送來的指令
int mode = MODE_CHECK;    // 這次拍照是記錄基準還是驗證
bool frameOk = false;     // X2 → X3
bool frameFail = false;   // X2 重試或 → X6
int retry = 0;

// 資料
uint8_t frame[vision::N * 2];   // RGB565 影像
bool hasUploadedFrame = false;  // 手機模式：有沒有收到照片
vision::Result result;
int baseCounts[vision::MAX_ROI] = {0, 0, 0};
bool hasBase = false;
uint32_t resultSeq = 0;         // 每回報一次 +1，網頁用來判斷有沒有新結果
String lastError = "";

Stream *a3Link = nullptr;         // 指令收發的序列埠
