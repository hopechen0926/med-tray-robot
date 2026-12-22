/*
  A1State.h —— A1 的設定與共用變數
  ---------------------------------------------------------------
  ★ 需要依實際情況修改的地方都集中在「設定」區。
*/
#pragma once
#include <Arduino.h>

// =====================================================================
//  設定
// =====================================================================

// 架空展示模式：1 = 車子架空（輪子不碰地），轉彎改用「時間 × 轉速」估算角度，
//               因為架空時車身不會轉，陀螺儀量不到；0 = 放在地上正常跑
#define BENCH_MODE 1
float BENCH_TURN_DPS = 90;   // 架空時假設每秒轉幾度（轉 90° 約 1 秒）

// 指令來源：0 = USB Serial Monitor（自己測試）；1 = 接 A3 的 UART（整合時）
#define A3_LINK_UART 1
const int A3_LINK_RX = 18;   // ★ 待確認：A1 收（接 A3 的 TX）
const int A3_LINK_TX = 21;   // ★ 待確認：A1 送（接 A3 的 RX）
const uint32_t LINK_BAUD = 115200;

// L298N（接線照第 10 週講義：IN 控制方向、EN 用 PWM 調速）★ 待確認
const int PIN_ENA = 4;   // 左輪 PWM
const int PIN_IN1 = 5;   // 左輪方向
const int PIN_IN2 = 6;
const int PIN_IN3 = 7;   // 右輪方向
const int PIN_IN4 = 15;
const int PIN_ENB = 16;  // 右輪 PWM
bool MOTOR_L_REVERSED = false;  // 車子往前時左輪卻倒轉，就改成 true
bool MOTOR_R_REVERSED = false;

// 光電測速模組 D0 ★ 待確認
//   ENC_COUNT = 2：左右都有；1：只裝左輪；0：沒有測速訊號 → 改用「時間 × 車速」估算距離
const int PIN_ENC_L = 1;
const int PIN_ENC_R = 2;
const int ENC_COUNT = 0;
// ENC_COUNT = 0 時才用到：PWM_CRUISE 下每秒前進幾公分（實測後修改，見 README）
float CM_PER_SEC_AT_CRUISE = 25.0;

// I2C：MPU9255 與 VL53L0X 共用（A1 沒有 LCD，可沿用課堂的 GPIO8、9）
const int I2C_SDA = 8;
const int I2C_SCL = 9;

// 車輪：量好實際輪徑再改
const float WHEEL_DIAMETER_CM = 6.5;
const int SLOTS_PER_REV = 20;     // 碼盤格數
const float CM_PER_PULSE = 3.14159f * WHEEL_DIAMETER_CM / SLOTS_PER_REV;

// 運動參數（實車調整）
int PWM_CRUISE = 140;             // 直行速度（0~255）；12/22 從 170 調小，電池較弱時兩輪才推得動
int PWM_SLOW = 120;               // 接近目標時的速度（原 130）
int PWM_TURN = 140;               // 原地轉彎速度（原 150）
float SLOW_ZONE_CM = 10;          // 離目標多近開始減速
float KP_HEADING = 4.0;           // 直行修正強度：偏 1° 時左右輪差多少 PWM
float TURN_EARLY_DEG = 4;         // 轉彎提早停的角度（抵銷慣性）
int YAW_SIGN = 1;                 // 往右轉時偏航角應該變大；變小就改成 -1
int OBSTACLE_CM = 30;             // 直行時前方多近算障礙物
unsigned long CLEAR_MS = 1000;    // 障礙物移開後等多久才繼續
unsigned long SEGMENT_TIMEOUT_MS = 15000;  // 一段路走太久就判定異常
unsigned long DEBUG_PRINT_MS = 500;   // 每隔多久在 Serial Monitor 印一次感測值（0 = 不印）

// ---------------------------------------------------------------------
//  路線表：每個床位一條路線
//    'F', n  直行 n 公分
//    'T', n  原地轉 n 度（正 = 右轉，負 = 左轉）
//    'W', n  直行到前方剩 n 公分（量床邊或牆）
//  返回時程式會自動反轉路線，不用另外寫。
// ---------------------------------------------------------------------
struct Segment {
  char type;
  int value;
};

// Demo：去程都只直行，送藥時不會有輪子倒轉（回程照樣：轉 180° → 直行 → 轉 180°）
const Segment ROUTE_BED1[] = {{'F', 100}};   // 原本：{{'F', 100}, {'T', 90}, {'W', 15}}
const Segment ROUTE_BED2[] = {{'F', 150}};   // 原本：{{'F', 150}, {'T', 90}, {'W', 15}}
const Segment ROUTE_BED3[] = {{'F', 200}};   // 原本：{{'F', 150}, {'T', -90}, {'W', 15}}

const Segment *const ROUTES[] = {ROUTE_BED1, ROUTE_BED2, ROUTE_BED3};
const int ROUTE_LEN[] = {1, 1, 1};   // 每條路線的段數，改路線時要一起改
const int BED_COUNT = 3;
const int MAX_SEGMENTS = 12;

// =====================================================================
//  共用變數
// =====================================================================

// Grafcet0 步驟
int X0 = 0;  // 初始化
int X1 = 0;  // 待命
int X2 = 0;  // 載入下一段路
int X3 = 0;  // 直行指定距離
int X4 = 0;  // 原地轉彎
int X5 = 0;  // 直行到牆
int X6 = 0;  // 回報到站／到家
int X7 = 0;  // 障礙物暫停
int X8 = 0;  // 停止並回報錯誤

const int CMD_NONE = 0, CMD_GO = 1, CMD_BACK = 2;

// 轉移條件
bool initDone = false;
int cmd = CMD_NONE;
bool stopRequest = false;   // A3 送 STOP
bool allDone = false;       // 路線走完
char segType = 0;           // 目前這段的種類
bool segDone = false;       // 這段走完
bool obstacle = false;      // 直行中遇到障礙物
bool pathClear = false;     // 障礙物已移開
bool segTimeout = false;

// 任務資料
int bed = 0;                // 目前任務的床號（1~3）
bool returning = false;     // false = 去程；true = 返回
Segment plan[MAX_SEGMENTS]; // 這趟要走的路線
int planLen = 0;
int segIndex = 0;
Segment record[MAX_SEGMENTS];  // 去程實際走的距離，返回時用
int recordLen = 0;
bool hasRecord = false;
String errReason = "";

// 每段的目標與起點
float segStartCm = 0;
float segStartYaw = 0;
float headingTarget = 0;
unsigned long segStartMs = 0;
unsigned long clearSinceMs = 0;
bool blockedSent = false;

// 感測值（Hardware.h 更新）
float yawDeg = 0;           // 累積偏航角，右轉為正
int tofCm = 999;            // 前方距離
float distanceCm = 0;       // 由測速模組換算的累積里程

Stream *a3Link = nullptr;
