// 電腦模擬用的「假硬體」：用簡單的運動模型取代馬達、測速模組、九軸、VL53L0X
#pragma once
// STATUS 指令用到的變數（實機由 Hardware.h 提供）
bool tofReady = true;
int tofRawMm = 0;
volatile long encL = 0, encR = 0;
#include <cmath>

namespace sim {
// 房間：x 0~300 cm、y 0~200 cm（y 往下），車子從護理站 (40, 40) 出發、車頭朝 +x
const double ROOM_W = 300, ROOM_H = 200;
double x = 40, y = 40, theta = 0;        // theta：度，右轉（順時針）為正
double vL = 0, vR = 0;                   // 輪速 cm/s
double pulseL = 0, pulseR = 0;           // 累積格數（可為小數）
const double VMAX = 40;                  // PWM 255 時約 40 cm/s
const double TRACK = 13;                 // 左右輪距 cm
const double RIGHT_WEAK = 0.93;          // 右輪比較弱，測試直行修正
unsigned long lastMs = 0;
unsigned long obstacleUntil = 0;         // 模擬有人擋在車前
double wheel(int pwm) {
  if (std::abs(pwm) < 90) return 0;      // 太小推不動
  return VMAX * pwm / 255.0;
}
double rayToWall() {                      // 車頭方向到牆的距離
  double r = theta * M_PI / 180, dx = cos(r), dy = sin(r), best = 1e9;
  if (dx > 1e-6) best = std::min(best, (ROOM_W - x) / dx);
  if (dx < -1e-6) best = std::min(best, (0 - x) / dx);
  if (dy > 1e-6) best = std::min(best, (ROOM_H - y) / dy);
  if (dy < -1e-6) best = std::min(best, (0 - y) / dy);
  return best;
}
void step() {
  double dt = (simNowMs - lastMs) / 1000.0;
  lastMs = simNowMs;
  double v = (vL + vR) / 2, w = (vL - vR) / TRACK * 180 / M_PI;  // 左輪快 → 右轉
  theta += w * dt;
  x += v * cos(theta * M_PI / 180) * dt;
  y += v * sin(theta * M_PI / 180) * dt;
  pulseL += std::abs(vL) * dt / CM_PER_PULSE;
  pulseR += std::abs(vR) * dt / CM_PER_PULSE;
}
}  // namespace sim

void setMotors(int left, int right) {
  sim::vL = sim::wheel(left);
  sim::vR = sim::wheel(right) * sim::RIGHT_WEAK;
}
void stopMotors() { setMotors(0, 0); }
bool hardwareInit() { sim::lastMs = simNowMs; return true; }
void gyroCalibrate() { yawDeg = 0; }
void updateSensors() {
  sim::step();
  yawDeg = sim::theta;
  distanceCm = (ENC_COUNT == 2 ? (floor(sim::pulseL) + floor(sim::pulseR)) / 2 : floor(sim::pulseL)) * CM_PER_PULSE;
  tofCm = (int)std::min(999.0, sim::rayToWall());
  if (simNowMs < sim::obstacleUntil) tofCm = std::min(tofCm, 20);
}
