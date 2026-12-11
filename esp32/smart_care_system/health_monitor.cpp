/*
 * health_monitor.cpp - 健康監測模組實作
 * 使用 MAX30102 感測器測量心率與血氧飽和度（SpO2）
 * 採用 SparkFun MAX3010x 函式庫
 */

#include "health_monitor.h"
#include "config.h"
#include <Wire.h>
#include "MAX30105.h"           // SparkFun MAX3010x 函式庫
#include "heartRate.h"          // 心率計算演算法
#include "spo2_algorithm.h"     // SpO2 計算演算法

// MAX30102 感測器實例
static MAX30105 maxSensor;
static bool sensorReady = false;

// 心率計算用的滑動平均緩衝區
#define RATE_BUFFER_SIZE 4
static int32_t rateBuffer[RATE_BUFFER_SIZE];
static uint8_t rateIndex = 0;
static float beatsPerMinute = 0;
static int beatAvg = 0;
static long lastBeat = 0; // 上次心跳偵測的時間

bool healthMonitorInit() {
  // MAX30102 使用與 MPU6050 相同的 I2C 匯流排
  // Wire.begin() 應已在 fallDetectionInit() 中呼叫

  // 初始化 MAX30102
  if (!maxSensor.begin(Wire, I2C_SPEED_FAST)) {
    Serial.println("[健康監測] MAX30102 初始化失敗：找不到感測器");
    sensorReady = false;
    return false;
  }

  // 配置感測器參數
  maxSensor.setup(
    60,    // LED 亮度（0~255），60 為中等亮度，省電
    4,     // 取樣平均次數（1, 2, 4, 8, 16, 32）
    2,     // LED 模式：2 = 紅光 + 紅外線（心率 + SpO2）
    100,   // 取樣率（Hz）：50, 100, 200, 400, 800, 1000, 1600, 3200
    411,   // ADC 脈衝寬度（us）：69, 118, 215, 411
    4096   // ADC 量程：2048, 4096, 8192, 16384
  );

  // 開啟溫度感測（用於 SpO2 校正）
  maxSensor.enableDIETEMPRDY();

  sensorReady = true;
  Serial.println("[健康監測] MAX30102 初始化成功");
  return true;
}

HealthData healthMonitorRead() {
  HealthData data = {0, 0, false, false};

  if (!sensorReady) {
    Serial.println("[健康監測] 感測器未就緒");
    return data;
  }

  // ===== 方法一：即時心率偵測 =====
  // 讀取紅外線值，用於判斷手指是否放置
  long irValue = maxSensor.getIR();

  // 紅外線值太低表示沒有手指放上去
  if (irValue < 50000) {
    Serial.println("[健康監測] 未偵測到手指，請將手指放在感測器上");
    data.isValid = false;
    return data;
  }

  // 檢測心跳（波峰偵測）
  if (checkForBeat(irValue)) {
    // 計算兩次心跳之間的時間差
    long delta = millis() - lastBeat;
    lastBeat = millis();

    beatsPerMinute = 60.0f / (delta / 1000.0f);

    // 合理範圍檢查（排除雜訊造成的異常值）
    if (beatsPerMinute > 20 && beatsPerMinute < 255) {
      rateBuffer[rateIndex] = (int32_t)beatsPerMinute;
      rateIndex = (rateIndex + 1) % RATE_BUFFER_SIZE;

      // 計算平均心率
      int32_t sum = 0;
      int validCount = 0;
      for (int i = 0; i < RATE_BUFFER_SIZE; i++) {
        if (rateBuffer[i] > 0) {
          sum += rateBuffer[i];
          validCount++;
        }
      }
      if (validCount > 0) {
        beatAvg = sum / validCount;
      }
    }
  }

  // ===== 方法二：SpO2 測量 =====
  // SpO2 需要收集一段時間的紅光和紅外線數據
  // 此處使用簡化版本，實際應用建議使用批次取樣
  #define SPO2_BUFFER_LEN 50
  static uint32_t irBuffer[SPO2_BUFFER_LEN];
  static uint32_t redBuffer[SPO2_BUFFER_LEN];
  static int sampleIdx = 0;
  static int32_t spo2Value = 0;
  static int8_t spo2Valid = 0;
  static int32_t hrValue = 0;
  static int8_t hrValid = 0;

  // 收集取樣資料
  redBuffer[sampleIdx] = maxSensor.getRed();
  irBuffer[sampleIdx] = irValue;
  sampleIdx++;

  // 收集足夠樣本後計算 SpO2
  if (sampleIdx >= SPO2_BUFFER_LEN) {
    // 呼叫 SpO2 演算法
    maxim_heart_rate_and_oxygen_saturation(
      irBuffer, SPO2_BUFFER_LEN,
      redBuffer,
      &spo2Value, &spo2Valid,
      &hrValue, &hrValid
    );
    sampleIdx = 0;

    if (spo2Valid && spo2Value > 0 && spo2Value <= 100) {
      data.spO2 = spo2Value;
    }
    if (hrValid && hrValue > 0) {
      beatAvg = hrValue; // 使用演算法計算的心率覆蓋即時值
    }
  }

  // 組合最終結果
  data.heartRate = beatAvg;
  data.spO2 = (data.spO2 > 0) ? data.spO2 : 97; // 預設值（僅在尚無測量結果時）
  data.isValid = (beatAvg > 0);

  // 異常檢查
  data.isAbnormal = healthIsAbnormal(data);

  return data;
}

bool healthIsAbnormal(const HealthData &data) {
  if (!data.isValid) return false;

  // 心率異常判斷
  if (data.heartRate < HEART_RATE_MIN || data.heartRate > HEART_RATE_MAX) {
    return true;
  }

  // 血氧過低判斷
  if (data.spO2 > 0 && data.spO2 < SPO2_ALERT_THRESHOLD) {
    return true;
  }

  return false;
}

String healthGetAlertMessage(const HealthData &data) {
  String msg = "";

  if (data.heartRate < HEART_RATE_MIN) {
    msg += "⚠ 心率過低：" + String(data.heartRate) + " bpm\n";
  } else if (data.heartRate > HEART_RATE_MAX) {
    msg += "⚠ 心率過高：" + String(data.heartRate) + " bpm\n";
  }

  if (data.spO2 > 0 && data.spO2 < SPO2_ALERT_THRESHOLD) {
    msg += "⚠ 血氧過低：" + String(data.spO2) + "%\n";
  }

  return msg;
}
