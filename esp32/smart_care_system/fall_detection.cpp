/*
 * fall_detection.cpp - 跌倒偵測模組實作
 *
 * 兩階段偵測流程（以 50 Hz 持續取樣，非阻塞）：
 * 1. 閾值篩選：合成加速度超過 FALL_THRESHOLD_G 或合成角速度超過
 *    FALL_GYRO_THRESHOLD_DPS 即為疑似跌倒，之後再收集 FALL_POST_IMPACT_SAMPLES 筆資料
 * 2. 確認：
 *    - AI 模式：將最近 50 筆 × 6 軸資料（m/s²、度/秒，Z-score 標準化）送入
 *      TFLite 模型推論，信心度超過門檻即確認
 *    - 閾值模式（無模型時）：衝擊後若接近靜止（≈1g），判定為跌倒
 *
 * 同時包含簡易計步器功能
 */

#include "fall_detection.h"
#include "config.h"
#include <Wire.h>
#include <math.h>

// TFLite 模型（自動偵測）
// fall_detection_model.h 由 ai_model/convert_to_header.py 產生，
// 內含 fall_detection_model[]、fall_detection_model_len、
// fall_detection_scaler_mean[]、fall_detection_scaler_std[]。
// 找不到或 ENABLE_AI 為 0 時停用 AI，不需安裝 TensorFlowLite_ESP32 也能編譯。
#if ENABLE_AI && defined(__has_include)
  #if __has_include("fall_detection_model.h")
    #define FALL_ML_ENABLED 1
  #endif
#endif
#ifndef FALL_ML_ENABLED
  #define FALL_ML_ENABLED 0
#endif

#if FALL_ML_ENABLED
  #include "fall_detection_model.h"
  // 注意：需安裝 TensorFlowLite_ESP32 函式庫
  #include <TensorFlowLite_ESP32.h>
  #include "tensorflow/lite/micro/all_ops_resolver.h"
  #include "tensorflow/lite/micro/micro_error_reporter.h"
  #include "tensorflow/lite/micro/micro_interpreter.h"
  #include "tensorflow/lite/schema/schema_generated.h"

  static_assert(FALL_MODEL_WINDOW_SIZE == TFLITE_WINDOW_SIZE,
                "模型窗口大小與 config.h 的 TFLITE_WINDOW_SIZE 不一致");
  static_assert(FALL_MODEL_NUM_AXES == TFLITE_NUM_AXES,
                "模型軸數與 config.h 的 TFLITE_NUM_AXES 不一致");
  static_assert(FALL_MODEL_INPUT_SIZE == TFLITE_INPUT_SIZE,
                "模型輸入大小與 config.h 的 TFLITE_INPUT_SIZE 不一致");

// TFLite 推論用變數
static tflite::MicroErrorReporter tflErrorReporter;
static tflite::AllOpsResolver tflResolver;
static const tflite::Model *tflModel = nullptr;
static tflite::MicroInterpreter *tflInterpreter = nullptr;
static TfLiteTensor *tflInputTensor = nullptr;
static TfLiteTensor *tflOutputTensor = nullptr;
alignas(16) static uint8_t tflArena[TFLITE_ARENA_SIZE];
#endif // FALL_ML_ENABLED

static bool tflModelLoaded = false;
static bool aiSwitchedOn = true;  // 網頁上的 AI 開關

// IMU 環形緩衝區（模型輸入單位）
// 每筆：ax, ay, az（m/s²）, gx, gy, gz（度/秒）
static float imuBuffer[TFLITE_WINDOW_SIZE][TFLITE_NUM_AXES];
static uint16_t bufHead = 0;   // 下一筆寫入位置（緩衝區滿時即為最舊一筆）
static uint16_t bufCount = 0;  // 目前已存筆數

// 跌倒確認狀態機
static int16_t pendingSamples = -1;  // -1：閒置；>=0：閾值觸發後剩餘待收集筆數
static float peakImpactG = 0.0f;     // 觸發後的最大加速度（g）

// 計步器變數
static uint32_t stepCount = 0;
static unsigned long lastStepTimeMs = 0;
static float prevMagnitude = 1.0f; // 上一次合成加速度

// 最近一筆讀數（給序列埠顯示用）
static ImuData lastImu = {0, 0, 0, 0, 0, 0};
static bool hasLastImu = false;

// 即時曲線用的環形緩衝區，第 n 筆放在 n % LIVE_MOTION_BUFFER
static MotionSample motionBuffer[LIVE_MOTION_BUFFER];
static uint32_t motionSeq = 0;  // 開機後的總筆數

// MPU6050 暫存器定義
#define MPU6050_REG_PWR_MGMT_1   0x6B
#define MPU6050_REG_SMPLRT_DIV   0x19
#define MPU6050_REG_CONFIG       0x1A
#define MPU6050_REG_ACCEL_CONFIG 0x1C
#define MPU6050_REG_GYRO_CONFIG  0x1B
#define MPU6050_REG_ACCEL_XOUT_H 0x3B

// 內部函式

// 寫入 MPU6050 暫存器
static bool mpuWriteRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return (Wire.endTransmission() == 0);
}

// 初始化 TFLite 模型
static void initTfLiteModel() {
#if FALL_ML_ENABLED
  // 載入模型（fall_detection_model[] 來自自動產生的標頭檔）
  tflModel = tflite::GetModel(fall_detection_model);
  if (tflModel == nullptr) {
    Serial.println("[跌倒偵測] TFLite 模型載入失敗，僅使用閾值偵測");
    return;
  }

  // 驗證模型版本
  if (tflModel->version() != TFLITE_SCHEMA_VERSION) {
    Serial.printf("[跌倒偵測] TFLite 模型版本不符：期望 %d，實際 %d，僅使用閾值偵測\n",
                  (int)TFLITE_SCHEMA_VERSION, (int)tflModel->version());
    return;
  }

  // 建立推論器
  static tflite::MicroInterpreter staticInterpreter(
    tflModel, tflResolver, tflArena, TFLITE_ARENA_SIZE, &tflErrorReporter);
  tflInterpreter = &staticInterpreter;

  // 配置張量記憶體
  if (tflInterpreter->AllocateTensors() != kTfLiteOk) {
    Serial.println("[跌倒偵測] TFLite 張量配置失敗（請加大 TFLITE_ARENA_SIZE），僅使用閾值偵測");
    tflInterpreter = nullptr;
    return;
  }

  // 取得輸入/輸出張量指標
  tflInputTensor = tflInterpreter->input(0);
  tflOutputTensor = tflInterpreter->output(0);

  // 檢查輸入/輸出格式（必須為 float32、300 個輸入）
  if (tflInputTensor == nullptr || tflOutputTensor == nullptr ||
      tflInputTensor->type != kTfLiteFloat32 ||
      tflOutputTensor->type != kTfLiteFloat32 ||
      tflInputTensor->bytes != TFLITE_INPUT_SIZE * sizeof(float)) {
    Serial.println("[跌倒偵測] TFLite 模型輸入/輸出格式不符（需 float32 × 300），僅使用閾值偵測");
    tflInterpreter = nullptr;
    return;
  }

  tflModelLoaded = true;
  Serial.printf("[跌倒偵測] TFLite 模型載入成功（模型 %u bytes，arena %u bytes）\n",
                (unsigned)fall_detection_model_len, (unsigned)TFLITE_ARENA_SIZE);
#else
  tflModelLoaded = false;
  Serial.println("[跌倒偵測] 沒有 fall_detection_model.h，使用閾值判斷");
#endif
}

// 將一筆 IMU 資料存入環形緩衝區（轉換為模型使用的單位）
static void pushImuSample(const ImuData &data) {
  float *slot = imuBuffer[bufHead];
  slot[0] = data.ax * GRAVITY_MS2;  // g → m/s²
  slot[1] = data.ay * GRAVITY_MS2;
  slot[2] = data.az * GRAVITY_MS2;
  slot[3] = data.gx;                // 度/秒（與訓練相同）
  slot[4] = data.gy;
  slot[5] = data.gz;

  bufHead = (bufHead + 1) % TFLITE_WINDOW_SIZE;
  if (bufCount < TFLITE_WINDOW_SIZE) bufCount++;
}

// 使用 AI 模型推論跌倒機率（以緩衝區中最近 50 筆資料）
static float runTfLiteInference() {
#if FALL_ML_ENABLED
  if (!tflModelLoaded || tflInterpreter == nullptr) {
    return -1.0f; // 模型不可用
  }
  if (bufCount < TFLITE_WINDOW_SIZE) {
    return -1.0f; // 資料尚未滿一個窗口
  }

  // 依時間由舊到新展平，並套用訓練時的 Z-score 標準化
  float *input = tflInputTensor->data.f;
  int idx = 0;
  for (int t = 0; t < TFLITE_WINDOW_SIZE; t++) {
    int slot = (bufHead + t) % TFLITE_WINDOW_SIZE; // bufHead 為最舊一筆
    for (int k = 0; k < TFLITE_NUM_AXES; k++) {
      input[idx] = (imuBuffer[slot][k] - fall_detection_scaler_mean[idx]) /
                   fall_detection_scaler_std[idx];
      idx++;
    }
  }

  // 執行推論
  if (tflInterpreter->Invoke() != kTfLiteOk) {
    Serial.println("[跌倒偵測] TFLite 推論失敗");
    return -1.0f;
  }

  // 取得輸出（跌倒機率）
  return tflOutputTensor->data.f[0];
#else
  return -1.0f;
#endif
}

// 閾值模式：檢查最近 N 筆資料是否接近靜止（合成加速度 ≈ 1g）
static bool isStillAfterImpact() {
  int n = FALL_STILLNESS_SAMPLES;
  if (n > (int)bufCount) n = bufCount;
  if (n <= 0) return false;

  float sumDeviation = 0.0f;
  for (int i = 1; i <= n; i++) {
    int slot = (bufHead + TFLITE_WINDOW_SIZE - i) % TFLITE_WINDOW_SIZE;
    float ax = imuBuffer[slot][0] / GRAVITY_MS2;
    float ay = imuBuffer[slot][1] / GRAVITY_MS2;
    float az = imuBuffer[slot][2] / GRAVITY_MS2;
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    sumDeviation += fabsf(mag - 1.0f);
  }
  return (sumDeviation / n) < FALL_STILLNESS_THRESHOLD_G;
}

// 簡易計步器：偵測加速度波峰
static void updateStepCounter(float magnitude) {
  unsigned long now = millis();

  // 偵測從低於閾值到超過閾值的跨越（上升沿）
  if (magnitude > STEP_THRESHOLD_G && prevMagnitude <= STEP_THRESHOLD_G) {
    // 確認兩步之間有足夠間隔，避免重複計數
    if (now - lastStepTimeMs > STEP_MIN_INTERVAL_MS) {
      stepCount++;
      lastStepTimeMs = now;
    }
  }
  prevMagnitude = magnitude;
}

// 公開函式

bool fallDetectionInit() {
  // 初始化 I2C（若尚未初始化）
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setClock(400000); // 400kHz 快速模式

  // MPU6050 開機預設是睡眠模式
  if (!mpuWriteRegister(MPU6050_REG_PWR_MGMT_1, 0x01)) { // 喚醒，時脈用 X 軸陀螺儀 PLL
    Serial.println("[跌倒偵測] MPU6050 初始化失敗：I2C 通訊錯誤");
    return false;
  }

  // 數位低通濾波 44Hz（DLPF_CFG=3），取樣率 1kHz / (1 + 19) = 50Hz
  mpuWriteRegister(MPU6050_REG_CONFIG, 0x03);
  mpuWriteRegister(MPU6050_REG_SMPLRT_DIV, 19);

  // 設定加速度量程為 ±8g
  if (!mpuWriteRegister(MPU6050_REG_ACCEL_CONFIG, 0x10)) {
    Serial.println("[跌倒偵測] 加速度量程設定失敗");
    return false;
  }

  // 設定角速度量程為 ±500 度/秒
  if (!mpuWriteRegister(MPU6050_REG_GYRO_CONFIG, 0x08)) {
    Serial.println("[跌倒偵測] 角速度量程設定失敗");
    return false;
  }

  Serial.printf("[跌倒偵測] MPU6050 初始化成功（取樣率 %d Hz）\n", IMU_SAMPLE_RATE_HZ);

  // 初始化 TFLite 模型（失敗不影響閾值偵測）
  initTfLiteModel();

  bufHead = 0;
  bufCount = 0;
  pendingSamples = -1;
  stepCount = 0;
  lastStepTimeMs = millis();
  return true;
}

bool fallReadImuData(ImuData &data) {
  // 從 MPU6050 讀取 14 bytes（加速度 6 + 溫度 2 + 角速度 6）
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(MPU6050_REG_ACCEL_XOUT_H);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  uint8_t bytesReceived = Wire.requestFrom((uint8_t)MPU6050_ADDR, (uint8_t)14);
  if (bytesReceived != 14) {
    return false;
  }

  // 讀取原始數據（高位元在前）
  int16_t rawAx = (Wire.read() << 8) | Wire.read();
  int16_t rawAy = (Wire.read() << 8) | Wire.read();
  int16_t rawAz = (Wire.read() << 8) | Wire.read();
  Wire.read(); Wire.read(); // 跳過溫度資料
  int16_t rawGx = (Wire.read() << 8) | Wire.read();
  int16_t rawGy = (Wire.read() << 8) | Wire.read();
  int16_t rawGz = (Wire.read() << 8) | Wire.read();

  // 轉換為物理單位
  // ±8g 量程：靈敏度 4096 LSB/g
  data.ax = (float)rawAx / 4096.0f;
  data.ay = (float)rawAy / 4096.0f;
  data.az = (float)rawAz / 4096.0f;

  // ±500 度/秒量程：靈敏度 65.5 LSB/(度/秒)
  data.gx = (float)rawGx / 65.5f;
  data.gy = (float)rawGy / 65.5f;
  data.gz = (float)rawGz / 65.5f;

  return true;
}

FallResult fallDetect() {
  FallResult result = {false, false, false, 0.0f, -1.0f};

  // 讀取一筆 IMU 資料
  ImuData imuData;
  if (!fallReadImuData(imuData)) {
    return result; // 讀取失敗，不觸發警報
  }
  lastImu = imuData;
  hasLastImu = true;

  // 計算合成加速度（g）與合成角速度（度/秒）
  float accelMag = sqrtf(imuData.ax * imuData.ax +
                         imuData.ay * imuData.ay +
                         imuData.az * imuData.az);
  float gyroMag = sqrtf(imuData.gx * imuData.gx +
                        imuData.gy * imuData.gy +
                        imuData.gz * imuData.gz);

  // 更新計步器與環形緩衝區
  updateStepCounter(accelMag);
  pushImuSample(imuData);
  motionBuffer[motionSeq % LIVE_MOTION_BUFFER] = {(int16_t)lroundf(imuData.ax * 100),
                                                  (int16_t)lroundf(imuData.ay * 100),
                                                  (int16_t)lroundf(imuData.az * 100)};
  motionSeq++;

  // 第一階段：閾值判定
  if (pendingSamples < 0) {
    if (accelMag > FALL_THRESHOLD_G || gyroMag > FALL_GYRO_THRESHOLD_DPS) {
      Serial.printf("[跌倒偵測] 閾值觸發！加速度=%.2fg，角速度=%.1f°/s，收集後續資料中...\n",
                    accelMag, gyroMag);
      pendingSamples = FALL_POST_IMPACT_SAMPLES;
      peakImpactG = accelMag;
    }
    return result;
  }

  // 觸發後持續收集資料（非阻塞），讓衝擊落在窗口中段
  if (accelMag > peakImpactG) peakImpactG = accelMag;
  pendingSamples--;
  if (pendingSamples > 0) {
    return result;
  }
  pendingSamples = -1;

  result.thresholdTriggered = true;
  result.impactMagnitude = peakImpactG;

  // 第二階段：AI 模型確認
  float confidence = aiSwitchedOn ? runTfLiteInference() : -1.0f;
  result.aiConfidence = confidence;

  if (confidence >= 0.0f) {
    // AI 模型可用，以其結果為準
    result.aiConfirmed = (confidence >= TFLITE_CONFIDENCE_THRESHOLD);
    result.fallDetected = result.aiConfirmed;
    Serial.printf("[跌倒偵測] AI 推論結果：信心度=%.2f，%s\n",
                  confidence,
                  result.aiConfirmed ? "確認跌倒" : "非跌倒");
  } else {
    // AI 關閉或模型不可用，退回純閾值判定：衝擊後接近靜止（倒地不起）視為跌倒
    if (isStillAfterImpact()) {
      result.fallDetected = true;
      Serial.println("[跌倒偵測] 閾值模式：衝擊後靜止，判定為跌倒");
    } else {
      Serial.println("[跌倒偵測] 閾值模式：衝擊後仍在活動，非跌倒");
    }
  }

  return result;
}

bool fallIsAiEnabled() {
  return tflModelLoaded && aiSwitchedOn;
}

void fallSetAiEnabled(bool enabled) {
  aiSwitchedOn = enabled;
}

uint16_t fallCopyMotion(uint32_t &nextSeq, MotionSample *out) {
  uint32_t oldest = motionSeq > LIVE_MOTION_BUFFER ? motionSeq - LIVE_MOTION_BUFFER : 0;
  if (nextSeq < oldest) nextSeq = oldest;
  uint16_t count = 0;
  while (nextSeq < motionSeq) out[count++] = motionBuffer[nextSeq++ % LIVE_MOTION_BUFFER];
  return count;
}

uint32_t fallGetStepCount() {
  return stepCount;
}

void fallResetStepCount() {
  stepCount = 0;
}

bool fallGetLastImu(ImuData &data) {
  data = lastImu;
  return hasLastImu;
}
