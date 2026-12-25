/*
 * fall_detection.h - 跌倒偵測模組標頭檔
 * 結合 MPU6050 感測器的閾值判斷與 TFLite 微型 AI 模型
 * 實現兩階段跌倒偵測：先快速閾值篩選，再用 AI 確認
 *
 * AI 模型來源：ai_model/train_fall_detection.py → convert_to_header.py
 * 產生的 fall_detection_model.h（放在本資料夾）。若該檔案不存在，
 * 會自動停用 AI，只使用閾值演算法。
 */

#ifndef FALL_DETECTION_H
#define FALL_DETECTION_H

#include <Arduino.h>

// MPU6050 讀數資料結構（換算後的物理單位）
struct ImuData {
  float ax, ay, az;  // 加速度（g）
  float gx, gy, gz;  // 角速度（度/秒）
};

// 跌倒偵測結果
struct FallResult {
  bool thresholdTriggered;  // 閾值是否觸發（並已完成確認流程）
  bool aiConfirmed;         // AI 是否確認跌倒
  bool fallDetected;        // 最終判定結果
  float impactMagnitude;    // 衝擊期間的最大加速度（g）
  float aiConfidence;       // AI 信心度（0~1），-1 表示未使用 AI
};

// 即時曲線用的加速度，單位 0.01 g
struct MotionSample {
  int16_t x, y, z;
};

// 初始化 MPU6050 與 TFLite 模型
bool fallDetectionInit();

// 讀取一筆 IMU 資料（加速度單位 g，角速度單位 度/秒）
bool fallReadImuData(ImuData &data);

// 取樣一次並執行跌倒偵測狀態機（閾值 + AI 兩階段）
// 由 sensorTask 以 IMU_SAMPLE_INTERVAL_MS（50 Hz）呼叫，與模型訓練取樣率一致；
// 非阻塞，只有在確認流程結束當下回傳的 fallDetected 才可能為 true
FallResult fallDetect();

// 目前是否用 AI 判斷（模型已載入，而且開關是開的）
bool fallIsAiEnabled();

// 開關 AI；關閉時只用閾值判斷。開機預設為開
void fallSetAiEnabled(bool enabled);

// 複製編號 nextSeq 之後的加速度，回傳筆數，nextSeq 更新成下一次要取的編號。
// 只保留最近 LIVE_MOTION_BUFFER 筆，out 至少要有這個大小；太久沒取會跳號
uint16_t fallCopyMotion(uint32_t &nextSeq, MotionSample *out);

// 取得目前步數
uint32_t fallGetStepCount();

// 重置步數計數器
void fallResetStepCount();

// 取得最近一筆 IMU 讀數（加速度 g、角速度 度/秒）；還沒有讀數時回傳 false
bool fallGetLastImu(ImuData &data);

#endif // FALL_DETECTION_H
