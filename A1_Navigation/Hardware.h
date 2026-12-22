/*
  Hardware.h —— A1 的硬體驅動（Datapath 最底層）
  ---------------------------------------------------------------
  馬達（L298N）、測速模組（中斷計數）、九軸（只讀陀螺儀 Z 軸算偏航角）、
  VL53L0X（Pololu VL53L0X 函式庫，和第 9 週相同）。
  Grafcet 只透過這裡的函式碰硬體，所以電腦模擬時可以整個換掉（test/SimHardware.h）。
*/
#pragma once
#include "A1State.h"
#include <Wire.h>
#include <VL53L0X.h>

// ---------------- 馬達 ----------------
static void driveOne(int pinEn, int pinA, int pinB, int pwm, bool reversed) {
  if (reversed) pwm = -pwm;
  if (pwm > 0) { digitalWrite(pinA, HIGH); digitalWrite(pinB, LOW); }
  else if (pwm < 0) { digitalWrite(pinA, LOW); digitalWrite(pinB, HIGH); }
  else { digitalWrite(pinA, LOW); digitalWrite(pinB, LOW); }  // 兩腳都 LOW = 煞車
  analogWrite(pinEn, constrain(abs(pwm), 0, 255));
}

// 左右輪 PWM：-255（倒轉）~ 255（正轉）
int cmdLeft = 0, cmdRight = 0;  // 目前送給馬達的 PWM（沒有測速模組時用來估算距離）

void setMotors(int left, int right) {
  cmdLeft = left;
  cmdRight = right;
  driveOne(PIN_ENA, PIN_IN1, PIN_IN2, left, MOTOR_L_REVERSED);
  driveOne(PIN_ENB, PIN_IN3, PIN_IN4, right, MOTOR_R_REVERSED);
}

void stopMotors() { setMotors(0, 0); }

// ---------------- 測速模組 ----------------
volatile long encL = 0, encR = 0;
volatile unsigned long lastL = 0, lastR = 0;
const unsigned long ENC_DEBOUNCE_US = 1500;  // 濾掉同一格的抖動

void IRAM_ATTR isrEncL() {
  unsigned long t = micros();
  if (t - lastL > ENC_DEBOUNCE_US) { encL++; lastL = t; }
}
void IRAM_ATTR isrEncR() {
  unsigned long t = micros();
  if (t - lastR > ENC_DEBOUNCE_US) { encR++; lastR = t; }
}

// 測速模組只會數格數，不分方向，所以原地轉彎時里程也會增加；
// 程式只在直行時用里程，每段開始時記下起點，所以不影響。
unsigned long lastDistUs = 0;

void updateDistance() {
  if (ENC_COUNT == 0) {  // 沒有測速模組：兩輪都往前時，用 PWM 比例 × 車速 × 時間估算
    unsigned long now = micros();
    float dt = (now - lastDistUs) / 1e6f;
    lastDistUs = now;
    if (cmdLeft > 0 && cmdRight > 0)
      distanceCm += CM_PER_SEC_AT_CRUISE * ((cmdLeft + cmdRight) / 2.0f / PWM_CRUISE) * dt;
    return;
  }
  long l, r;
  noInterrupts();
  l = encL; r = encR;
  interrupts();
  float pulses = (ENC_COUNT == 2) ? (l + r) / 2.0f : (float)l;
  distanceCm = pulses * CM_PER_PULSE;
}

// ---------------- 九軸（陀螺儀 Z 軸）----------------
const uint8_t MPU_ADDR = 0x68;
const float GYRO_LSB_PER_DPS = 65.5f;  // ±500 dps
float gyroBiasZ = 0;
unsigned long lastYawUs = 0;

static void mpuWrite(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

static int16_t readGyroZRaw() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x47);  // GYRO_ZOUT_H
  Wire.endTransmission(false);
  Wire.requestFrom((int)MPU_ADDR, 2);
  if (Wire.available() < 2) return 0;
  int16_t hi = Wire.read(), lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

bool gyroInit() {
  mpuWrite(0x6B, 0x00);  // 喚醒
  delay(100);
  mpuWrite(0x1A, 0x03);  // 低通濾波約 41 Hz
  mpuWrite(0x1B, 0x08);  // 陀螺儀 ±500 dps
  // 校正零點：開機時車子必須靜止約 1 秒
  long sum = 0;
  const int n = 400;
  for (int i = 0; i < n; i++) { sum += readGyroZRaw(); delay(2); }
  gyroBiasZ = sum / (float)n;
  lastYawUs = micros();
  Serial.printf("# [A1] gyro bias = %.1f\n", gyroBiasZ);
  return true;
}

// 重新校正陀螺儀零點（CAL 指令，車子要靜止）
void gyroCalibrate() {
  stopMotors();
  gyroInit();
  yawDeg = 0;
}

// 積分陀螺儀角速度得到偏航角（右轉為正）。晶片朝上平放時，右轉的 Z 軸角速度為負。
void updateYaw() {
  unsigned long now = micros();
  float dt = (now - lastYawUs) / 1e6f;
  lastYawUs = now;
#if BENCH_MODE
  // 架空：車身不會轉，改用送給馬達的方向估算（左進右退 = 右轉）
  if (cmdLeft > 0 && cmdRight < 0) yawDeg += BENCH_TURN_DPS * dt;
  else if (cmdLeft < 0 && cmdRight > 0) yawDeg -= BENCH_TURN_DPS * dt;
  return;
#endif
  float rate = (readGyroZRaw() - gyroBiasZ) / GYRO_LSB_PER_DPS;
  yawDeg += -rate * YAW_SIGN * dt;
}

// ---------------- VL53L0X ----------------
VL53L0X tof;
bool tofReady = false;
int tofRawMm = 0;  // 感測器原始讀值（mm）

bool tofInit() {
  tof.setTimeout(100);
  if (!tof.init()) return false;
  tof.startContinuous(40);  // 每 40 ms 量一次
  return true;
}

// 非阻塞：有新資料才讀，沒有就沿用上一筆
void updateTof() {
  if (!tofReady) return;
  if ((tof.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) == 0) return;
  uint16_t mm = tof.readRangeContinuousMillimeters();
  bool to = tof.timeoutOccurred();
  tofRawMm = to ? -1 : mm;  // 除錯用：-1 = 逾時；8190 左右 = 前方沒有東西
  if (!to && mm < 2000) tofCm = mm / 10;
  else tofCm = 999;  // 太遠或量不到
}

// ---------------- 全部初始化 ----------------
bool hardwareInit() {
  pinMode(PIN_IN1, OUTPUT); pinMode(PIN_IN2, OUTPUT);
  pinMode(PIN_IN3, OUTPUT); pinMode(PIN_IN4, OUTPUT);
  pinMode(PIN_ENA, OUTPUT); pinMode(PIN_ENB, OUTPUT);
  stopMotors();

  if (ENC_COUNT >= 1) {
    pinMode(PIN_ENC_L, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_L), isrEncL, RISING);
  }
  if (ENC_COUNT == 2) {
    pinMode(PIN_ENC_R, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_R), isrEncR, RISING);
  }

  Wire.begin(I2C_SDA, I2C_SCL);
  bool ok = gyroInit();
  lastDistUs = micros();
  tofReady = tofInit();
  if (!tofReady) Serial.println("# [A1] VL53L0X init failed");
#if BENCH_MODE
  Serial.println("# [A1] BENCH_MODE: 架空展示，轉彎角度用時間估算");
#endif
  return ok && tofReady;
}

// 每次 loop 都要呼叫：更新所有感測值
void updateSensors() {
  updateYaw();
  updateTof();
  updateDistance();
}
