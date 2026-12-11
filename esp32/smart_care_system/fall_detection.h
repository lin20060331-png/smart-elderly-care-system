/*
 * fall_detection.h - 跌倒偵測模組標頭檔
 * 結合 MPU6050 感測器的閾值判斷與 TFLite 微型 AI 模型
 * 實現兩階段跌倒偵測：先快速閾值篩選，再用 AI 確認
 */

#ifndef FALL_DETECTION_H
#define FALL_DETECTION_H

#include <Arduino.h>

// MPU6050 原始資料結構
struct ImuData {
  float ax, ay, az;  // 加速度（g）
  float gx, gy, gz;  // 角速度（度/秒）
};

// 跌倒偵測結果
struct FallResult {
  bool thresholdTriggered;  // 閾值是否觸發
  bool aiConfirmed;         // AI 是否確認跌倒
  bool fallDetected;        // 最終判定結果
  float impactMagnitude;    // 衝擊力大小（g）
  float aiConfidence;       // AI 信心度（0~1）
};

// 初始化 MPU6050 與 TFLite 模型
bool fallDetectionInit();

// 讀取 IMU 原始資料
bool fallReadImuData(ImuData &data);

// 執行跌倒偵測（含閾值 + AI 兩階段）
FallResult fallDetect();

// 取得目前步數
uint32_t fallGetStepCount();

// 重置步數計數器
void fallResetStepCount();

#endif // FALL_DETECTION_H
