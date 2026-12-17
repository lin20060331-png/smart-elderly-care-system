/*
 * health_monitor.cpp - 健康監測模組實作
 * 使用 MAX30102 感測器測量心率與血氧飽和度（SpO2）
 * 採用 SparkFun MAX3010x 函式庫
 *
 * 取樣方式：
 *   - 感測器內部 100Hz 取樣、4 次平均 → 有效取樣率 25Hz（與 spo2_algorithm 的 FreqS 一致）
 *   - healthMonitorUpdate() 由 sensorTask 以 50 Hz 呼叫，以非阻塞方式讀出 FIFO 中所有新樣本
 *   - 每個樣本都送入 checkForBeat() 計算心率
 *   - SpO2 使用 100 筆（4 秒）滑動窗口，每收集 25 筆新樣本（1 秒）重新計算一次
 *   - 沒有有效量測時回報 0 / 無效，絕不使用預設值
 */

#include "health_monitor.h"
#include "config.h"

#if ENABLE_HEALTH

#include <Wire.h>
#include "MAX30105.h"           // SparkFun MAX3010x 函式庫
#include "heartRate.h"          // 心率計算演算法
#include "spo2_algorithm.h"     // SpO2 計算演算法

// MAX30102 感測器實例
static MAX30105 maxSensor;
static bool sensorReady = false;

// 心率（checkForBeat）
#define RATE_BUFFER_SIZE 4
static uint8_t rateBuffer[RATE_BUFFER_SIZE];
static uint8_t rateIndex = 0;
static uint8_t rateCount = 0;           // 已累積的有效心跳數
static int beatAvg = 0;                 // 平均心率（bpm）
static unsigned long lastBeatMs = 0;    // 上次心跳偵測的時間
static unsigned long lastValidHrMs = 0; // 上次得到有效心率的時間

// SpO2（Maxim 演算法）
#define SPO2_BUFFER_LEN 100             // 4 秒 @25Hz（演算法 BUFFER_SIZE 上限）
#define SPO2_STEP_SAMPLES 25            // 每 25 筆新樣本重新計算一次
static uint32_t irBuffer[SPO2_BUFFER_LEN];
static uint32_t redBuffer[SPO2_BUFFER_LEN];
static int spo2SampleCount = 0;         // 緩衝區中已有的樣本數
static int spo2NewSamples = 0;          // 上次計算後新增的樣本數
static int lastSpo2 = 0;                // 最近一次有效 SpO2（%）
static unsigned long lastValidSpo2Ms = 0;

static bool fingerPresent = false;

// 清除所有量測狀態（手指移開時）
static void resetMeasurements() {
  for (int i = 0; i < RATE_BUFFER_SIZE; i++) rateBuffer[i] = 0;
  rateIndex = 0;
  rateCount = 0;
  beatAvg = 0;
  lastBeatMs = 0;
  lastValidHrMs = 0;
  spo2SampleCount = 0;
  spo2NewSamples = 0;
  lastSpo2 = 0;
  lastValidSpo2Ms = 0;
}

// 樣本時間軸：FIFO 的資料常常是一批一起讀出來，不能用讀取當下的 millis() 算心跳間隔，
// 改成每個樣本固定加 HEALTH_SAMPLE_PERIOD_MS（25 Hz = 40 ms）
static unsigned long sampleClockMs = 0;

// 處理一個樣本（紅光、紅外線）
static void processSample(uint32_t red, uint32_t ir) {
  sampleClockMs += HEALTH_SAMPLE_PERIOD_MS;
  unsigned long sampleMs = sampleClockMs; // 用來算心跳間隔
  unsigned long now = millis();           // 用來判斷資料是否過期

  // 紅外線值太低表示沒有手指 / 未配戴
  if (ir < HEALTH_FINGER_IR_THRESHOLD) {
    if (fingerPresent) {
      Serial.println("[健康監測] 未偵測到手指，請將手指放在感測器上");
      resetMeasurements();
    }
    fingerPresent = false;
    return;
  }
  fingerPresent = true;

  // 心率：波峰偵測
  if (checkForBeat((long)ir)) {
    if (lastBeatMs > 0) {
      unsigned long delta = sampleMs - lastBeatMs;
      float bpm = 60000.0f / (float)delta;

      // 合理範圍檢查（排除雜訊造成的異常值）
      if (bpm > 20.0f && bpm < 255.0f) {
        rateBuffer[rateIndex] = (uint8_t)bpm;
        rateIndex = (rateIndex + 1) % RATE_BUFFER_SIZE;
        if (rateCount < RATE_BUFFER_SIZE) rateCount++;

        // 累積足夠心跳後才計算平均心率
        if (rateCount >= RATE_BUFFER_SIZE) {
          int sum = 0;
          for (int i = 0; i < RATE_BUFFER_SIZE; i++) sum += rateBuffer[i];
          beatAvg = sum / RATE_BUFFER_SIZE;
          lastValidHrMs = now;
        }
      }
    }
    lastBeatMs = sampleMs;
  }

  // SpO2：滑動窗口
  if (spo2SampleCount < SPO2_BUFFER_LEN) {
    redBuffer[spo2SampleCount] = red;
    irBuffer[spo2SampleCount] = ir;
    spo2SampleCount++;
  } else {
    // 窗口已滿：整體左移一筆，新樣本放在最後
    memmove(redBuffer, redBuffer + 1, (SPO2_BUFFER_LEN - 1) * sizeof(uint32_t));
    memmove(irBuffer, irBuffer + 1, (SPO2_BUFFER_LEN - 1) * sizeof(uint32_t));
    redBuffer[SPO2_BUFFER_LEN - 1] = red;
    irBuffer[SPO2_BUFFER_LEN - 1] = ir;
  }
  spo2NewSamples++;

  if (spo2SampleCount >= SPO2_BUFFER_LEN && spo2NewSamples >= SPO2_STEP_SAMPLES) {
    spo2NewSamples = 0;

    int32_t spo2Value = 0;
    int8_t spo2Valid = 0;
    int32_t hrValue = 0;
    int8_t hrValid = 0;
    maxim_heart_rate_and_oxygen_saturation(
      irBuffer, SPO2_BUFFER_LEN,
      redBuffer,
      &spo2Value, &spo2Valid,
      &hrValue, &hrValid
    );

    if (spo2Valid && spo2Value > 0 && spo2Value <= 100) {
      lastSpo2 = (int)spo2Value;
      lastValidSpo2Ms = now;
    }
  }
}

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
    100,   // 取樣率（Hz）：100Hz ÷ 4 次平均 = 有效 25Hz
    411,   // ADC 脈衝寬度（us）：69, 118, 215, 411
    4096   // ADC 量程：2048, 4096, 8192, 16384
  );

  resetMeasurements();
  fingerPresent = false;
  sensorReady = true;
  Serial.println("[健康監測] MAX30102 初始化成功");
  return true;
}

void healthMonitorUpdate() {
  if (!sensorReady) return;

  // 非阻塞：讀取感測器 FIFO 中的新資料（不使用會阻塞的 getIR()/getRed()）
  maxSensor.check();
  while (maxSensor.available()) {
    uint32_t red = maxSensor.getFIFORed();
    uint32_t ir = maxSensor.getFIFOIR();
    maxSensor.nextSample();
    processSample(red, ir);
  }
}

HealthData healthMonitorRead() {
  HealthData data = {0, 0, false, false};

  if (!sensorReady || !fingerPresent) {
    return data;
  }

  unsigned long now = millis();

  // 僅回報近期內的有效量測；沒有則為 0
  if (beatAvg > 0 && lastValidHrMs > 0 && now - lastValidHrMs < HEALTH_DATA_STALE_MS) {
    data.heartRate = beatAvg;
  }
  if (lastSpo2 > 0 && lastValidSpo2Ms > 0 && now - lastValidSpo2Ms < HEALTH_DATA_STALE_MS) {
    data.spO2 = lastSpo2;
  }

  // 心率與血氧都有實際量測值才視為有效
  data.isValid = (data.heartRate > 0 && data.spO2 > 0);

  // 異常檢查
  data.isAbnormal = healthIsAbnormal(data);

  return data;
}

#else  // ENABLE_HEALTH == 0：沒有 MAX30102，永遠回報「沒有量測」

bool healthMonitorInit() {
  Serial.println("[健康監測] 已停用（config.h 的 ENABLE_HEALTH = 0）");
  return false;
}

void healthMonitorUpdate() {}

HealthData healthMonitorRead() {
  HealthData data = {0, 0, false, false};
  return data;
}

#endif // ENABLE_HEALTH

bool healthIsAbnormal(const HealthData &data) {
  if (!data.isValid) return false;

  // 心率異常判斷（正常範圍 HEART_RATE_MIN ~ HEART_RATE_MAX）
  if (data.heartRate < HEART_RATE_MIN || data.heartRate > HEART_RATE_MAX) {
    return true;
  }

  // 血氧過低判斷
  if (data.spO2 > 0 && data.spO2 < SPO2_ALERT_THRESHOLD) {
    return true;
  }

  return false;
}

bool healthIsHeartRateAbnormal(const HealthData &data) {
  if (!data.isValid) return false;
  return (data.heartRate < HEART_RATE_MIN || data.heartRate > HEART_RATE_MAX);
}

bool healthIsSpO2Low(const HealthData &data) {
  if (!data.isValid) return false;
  return (data.spO2 > 0 && data.spO2 < SPO2_ALERT_THRESHOLD);
}

String healthGetAlertMessage(const HealthData &data) {
  String msg = "";

  if (data.heartRate < HEART_RATE_MIN) {
    msg += "心率過低：" + String(data.heartRate) + " bpm\n";
  } else if (data.heartRate > HEART_RATE_MAX) {
    msg += "心率過高：" + String(data.heartRate) + " bpm\n";
  }

  if (data.spO2 > 0 && data.spO2 < SPO2_ALERT_THRESHOLD) {
    msg += "血氧過低：" + String(data.spO2) + "%\n";
  }

  return msg;
}
