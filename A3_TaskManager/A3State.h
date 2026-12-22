/*
  A3State.h —— A3 的設定與共用變數
  ---------------------------------------------------------------
  ★ 需要依實際情況修改的地方都集中在「設定」區。
*/
#pragma once
#include <Arduino.h>

// =====================================================================
//  設定
// =====================================================================

// 連線方式 LINK_MODE：
//   1 = 自己測試：A1、A2 都用 USB Serial Monitor 假裝
//       輸入 A1:ARRIVED,1 代表 A1 送來 ARRIVED,1；輸入 A2:BASE,2,3,1 代表 A2 送來 BASE,2,3,1
//   2 = A2 已接上、A1 還沒：A2 走 Serial2（真的），A1 用 USB 假裝
//   3 = A1 已接上、A2 還沒：A1 走 Serial1（真的），A2 用 USB 假裝
//   0 = 整合：A1 接 Serial1、A2 接 Serial2
#ifdef LINKS_ON_USB              // 舊設定相容（電腦模擬用）
#define LINK_MODE (LINKS_ON_USB ? 1 : 0)
#else
#define LINK_MODE 0
#endif
#define A1_ON_USB (LINK_MODE == 1 || LINK_MODE == 2)
#define A2_ON_USB (LINK_MODE == 1 || LINK_MODE == 3)

const int A1_RX = 17, A1_TX = 18;   // ★ 待確認：接 A1 的 TX／RX（交叉接、共地）
const int A2_RX = 6, A2_TX = 7;     // ★ 待確認：接 A2 的 TX／RX
const uint32_t LINK_BAUD = 115200;

// 觸控 LCD 的腳位設定在 TFT_eSPI 的 User_Setup.h（第 7 週講義），這裡不用設。
// 觸控校正值：第一次開機會自動跑三點校正並把 5 個數字印到 Serial Monitor，
// 把它們填到這裡，之後就不用每次校正。全部為 0 = 開機時校正。
uint16_t TOUCH_CAL[5] = {276, 3397, 376, 3311, 1};  // 12/22 校正值

const int BUZZER_PIN = 15;          // ★ 待確認：無源蜂鳴器
const int LED_GREEN = 1;            // ★ 待確認
const int LED_RED = 2;              // ★ 待確認

// 床位資料：第 k 床對應藥盤第 k 格（英文顯示；LCD 內建字型不支援中文）
const int BED_COUNT = 3;
const char *BED_NAME[BED_COUNT] = {"Mrs. Wang", "Mr. Chen", "Mrs. Lin"};

// 逾時與次數
const unsigned long A2_REPLY_TIMEOUT_MS = 5000;     // 等 A2 數完藥丸
const unsigned long SIGN_TIMEOUT_MS = 120000;       // 到床邊後多久沒簽收就通報
const unsigned long REMIND_EVERY_MS = 10000;        // 等簽收時每隔多久提醒一次
const int MAX_REMINDERS = 2;                        // 「藥還在」最多重新提醒幾次
const unsigned long PING_EVERY_MS = 1000;           // 心跳間隔
const unsigned long OFFLINE_AFTER_MS = 3000;        // 多久沒回 PONG 算離線

// =====================================================================
//  共用變數
// =====================================================================

// Grafcet0 步驟
int X0 = 0;  // 初始化
int X1 = 0;  // 待命裝藥
int X2 = 0;  // 記錄基準
int X3 = 0;  // 選擇床位
int X4 = 0;  // 移動中
int X5 = 0;  // 等待簽收
int X6 = 0;  // 拍照驗證
int X7 = 0;  // 通報異常
int X8 = 0;  // 返回

// 觸控按鈕代碼
const int BTN_NONE = 0, BTN_LOADED = 1, BTN_BED1 = 2, BTN_BED2 = 3, BTN_BED3 = 4,
          BTN_RECOUNT = 5, BTN_TAKEN = 6, BTN_HANDLED = 7;

// 驗證結果
const int V_NONE = 0, V_OK = 1, V_STILL = 2, V_WRONG = 3;

// 轉移條件（事件旗標：由通訊或觸控設定，進入下一步時清除）
bool initDone = false;
int btn = BTN_NONE;           // 這一輪按下的按鈕
bool evBase = false;          // 收到 A2 的 BASE
bool evCheck = false;         // 收到 A2 的 CHECK
bool evA2Err = false;         // A2 回報錯誤
bool evArrived = false;       // 收到 A1 的 ARRIVED
bool evHome = false;          // 收到 A1 的 HOME
bool evA1Err = false;         // A1 回報錯誤
bool a2Timeout = false;
bool signTimeout = false;
int verdict = V_NONE;         // X6 算出的驗證結果
bool away = false;            // 車子目前不在護理站
bool blocked = false;         // A1 回報受阻（顯示用）

// 任務資料
int bed = 0;                  // 這趟要送的床號 1~3
int baseCounts[BED_COUNT] = {0, 0, 0};
int nowCounts[BED_COUNT] = {0, 0, 0};
int reminders = 0;
String alarmReason = "";
String a1ErrText = "", a2ErrText = "";
unsigned long stepStartMs = 0;
unsigned long lastRemindMs = 0;

// 心跳
bool a1Online = false, a2Online = false;
unsigned long a1LastPong = 0, a2LastPong = 0, lastPingMs = 0;

// 任務紀錄（最近 10 筆）
struct LogEntry {
  int bed;
  String result;
  unsigned long ms;
};
LogEntry missionLog[10];
int logCount = 0;
