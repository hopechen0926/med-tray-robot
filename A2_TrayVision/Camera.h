/*
  Camera.h —— OV7725 驅動（只有 IMAGE_SOURCE_PHONE = 0 時才會用到）
  ---------------------------------------------------------------
  接線與設定沿用第 12 週 OV7725_Camera_18wire.ino（ESP32-S3-DevKitC-1）。
  RESET 接 3V3、PWDN 接 GND；RESET 不可接 5V。
*/
#pragma once
#include "A2State.h"

#if !IMAGE_SOURCE_PHONE
#include "esp_camera.h"

#define CAM_SIOD 14
#define CAM_SIOC 17
#define CAM_XCLK 12
#define CAM_PCLK 15
#define CAM_VSYNC 16
#define CAM_HREF 13
#define CAM_D0 8   // OV7725 D2
#define CAM_D1 4   // OV7725 D3
#define CAM_D2 9   // OV7725 D4
#define CAM_D3 5   // OV7725 D5
#define CAM_D4 10  // OV7725 D6
#define CAM_D5 6   // OV7725 D7
#define CAM_D6 11  // OV7725 D8
#define CAM_D7 7   // OV7725 D9

bool cameraInit() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = CAM_D0; config.pin_d1 = CAM_D1; config.pin_d2 = CAM_D2; config.pin_d3 = CAM_D3;
  config.pin_d4 = CAM_D4; config.pin_d5 = CAM_D5; config.pin_d6 = CAM_D6; config.pin_d7 = CAM_D7;
  config.pin_xclk = CAM_XCLK;
  config.pin_pclk = CAM_PCLK;
  config.pin_vsync = CAM_VSYNC;
  config.pin_href = CAM_HREF;
  config.pin_sccb_sda = CAM_SIOD;
  config.pin_sccb_scl = CAM_SIOC;
  config.pin_pwdn = -1;
  config.pin_reset = -1;
  config.xclk_freq_hz = 10000000;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size = FRAMESIZE_QQVGA;  // 160×120，和 Vision.h 一致
  config.jpeg_quality = 12;
  config.fb_count = 1;
  config.fb_location = CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;  // 與第 12 週範例相同；拍照時先丟一張舊畫面

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("# [ERROR] Camera init failed: 0x%X\n", (unsigned)err);
    return false;
  }
  return true;
}

// 拍一張照片並複製到 frame[]；成功回傳 true
bool cameraCapture(uint8_t *dst) {
  camera_fb_t *fb = esp_camera_fb_get();          // 先丟掉一張，讓曝光跟上補光
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();
  if (!fb) return false;
  bool ok = (fb->len == (size_t)(vision::N * 2));
  if (ok) memcpy(dst, fb->buf, fb->len);
  esp_camera_fb_return(fb);
  return ok;
}
#endif
