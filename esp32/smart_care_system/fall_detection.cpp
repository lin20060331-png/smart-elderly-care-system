/*
 * fall_detection.cpp - 跌倒偵測模組實作
 *
 * 兩階段偵測流程：
 * 1. 閾值篩選：計算合成加速度，超過 FALL_THRESHOLD_G 即為疑似跌倒
 * 2. AI 確認：將 IMU 六軸資料送入 TFLite 模型推論，信心度超過門檻即確認
 *
 * 同時包含簡易計步器功能
 */

#include "fall_detection.h"
#include "config.h"
#include <Wire.h>

// ==================== TFLite 相關引入 ====================
// 注意：需安裝 TensorFlowLite_ESP32 函式庫
#include <TensorFlowLite_ESP32.h>
#include "tensorflow/lite/micro/all_ops_resolver.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"

// ==================== TFLite 模型資料（佔位符） ====================
// 實際部署時，將訓練好的 .tflite 模型轉換為 C 陣列後替換此處
// 使用 xxd -i model.tflite > model_data.h 產生
// 以下為一個極簡的佔位模型（無效，僅示意結構）
alignas(16) static const unsigned char fallModelData[] = {
  // ===== 佔位符：請替換為實際的 TFLite 模型二進位資料 =====
  // 模型輸入：6 個浮點數（ax, ay, az, gx, gy, gz）
  // 模型輸出：1 個浮點數（跌倒機率 0~1）
  //
  // 產生方式：
  //   1. 使用 Python + TensorFlow 訓練跌倒偵測模型
  //   2. 轉換為 TFLite：converter = tf.lite.TFLiteConverter.from_saved_model(...)
  //   3. 量化：converter.optimizations = [tf.lite.Optimize.DEFAULT]
  //   4. 匯出：open("model.tflite","wb").write(converter.convert())
  //   5. 轉 C 陣列：xxd -i model.tflite > model_data.h
  0x00  // 佔位位元組
};
static const unsigned int fallModelDataLen = sizeof(fallModelData);

// ==================== TFLite 推論用變數 ====================
static tflite::AllOpsResolver tflResolver;
static const tflite::Model *tflModel = nullptr;
static tflite::MicroInterpreter *tflInterpreter = nullptr;
static TfLiteTensor *tflInputTensor = nullptr;
static TfLiteTensor *tflOutputTensor = nullptr;
static uint8_t tflArena[TFLITE_ARENA_SIZE] __attribute__((aligned(16)));
static bool tflModelLoaded = false;

// ==================== 計步器變數 ====================
static uint32_t stepCount = 0;
static unsigned long lastStepTimeMs = 0;
static float prevMagnitude = 1.0f; // 上一次合成加速度

// ==================== MPU6050 暫存器定義 ====================
#define MPU6050_REG_PWR_MGMT_1   0x6B
#define MPU6050_REG_ACCEL_CONFIG 0x1C
#define MPU6050_REG_GYRO_CONFIG  0x1B
#define MPU6050_REG_ACCEL_XOUT_H 0x3B

// ==================== 內部函式 ====================

// 寫入 MPU6050 暫存器
static bool mpuWriteRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(reg);
  Wire.write(value);
  return (Wire.endTransmission() == 0);
}

// 初始化 TFLite 模型
static void initTfLiteModel() {
  // 載入模型
  tflModel = tflite::GetModel(fallModelData);
  if (tflModel == nullptr) {
    Serial.println("[跌倒偵測] TFLite 模型載入失敗，僅使用閾值偵測");
    return;
  }

  // 驗證模型版本
  if (tflModel->version() != TFLITE_SCHEMA_VERSION) {
    Serial.printf("[跌倒偵測] TFLite 模型版本不符：期望 %d，實際 %d\n",
                  TFLITE_SCHEMA_VERSION, tflModel->version());
    return;
  }

  // 建立推論器
  static tflite::MicroInterpreter staticInterpreter(
    tflModel, tflResolver, tflArena, TFLITE_ARENA_SIZE);
  tflInterpreter = &staticInterpreter;

  // 配置張量記憶體
  if (tflInterpreter->AllocateTensors() != kTfLiteOk) {
    Serial.println("[跌倒偵測] TFLite 張量配置失敗");
    tflInterpreter = nullptr;
    return;
  }

  // 取得輸入/輸出張量指標
  tflInputTensor = tflInterpreter->input(0);
  tflOutputTensor = tflInterpreter->output(0);
  tflModelLoaded = true;

  Serial.println("[跌倒偵測] TFLite 模型載入成功");
}

// 使用 AI 模型推論跌倒機率
static float runTfLiteInference(const ImuData &data) {
  if (!tflModelLoaded || tflInterpreter == nullptr) {
    // 模型不可用，回傳 -1 表示無法推論
    return -1.0f;
  }

  // 將六軸數據填入輸入張量
  tflInputTensor->data.f[0] = data.ax;
  tflInputTensor->data.f[1] = data.ay;
  tflInputTensor->data.f[2] = data.az;
  tflInputTensor->data.f[3] = data.gx;
  tflInputTensor->data.f[4] = data.gy;
  tflInputTensor->data.f[5] = data.gz;

  // 執行推論
  if (tflInterpreter->Invoke() != kTfLiteOk) {
    Serial.println("[跌倒偵測] TFLite 推論失敗");
    return -1.0f;
  }

  // 取得輸出（跌倒機率）
  float confidence = tflOutputTensor->data.f[0];
  return confidence;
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

// ==================== 公開函式 ====================

bool fallDetectionInit() {
  // 初始化 I2C（若尚未初始化）
  Wire.begin(MPU6050_SDA_PIN, MPU6050_SCL_PIN);
  Wire.setClock(400000); // 400kHz 快速模式

  // 喚醒 MPU6050（預設為睡眠模式）
  if (!mpuWriteRegister(MPU6050_REG_PWR_MGMT_1, 0x00)) {
    Serial.println("[跌倒偵測] MPU6050 初始化失敗：I2C 通訊錯誤");
    return false;
  }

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

  Serial.println("[跌倒偵測] MPU6050 初始化成功");

  // 初始化 TFLite 模型（失敗不影響閾值偵測）
  initTfLiteModel();

  stepCount = 0;
  lastStepTimeMs = millis();
  return true;
}

bool fallReadImuData(ImuData &data) {
  // 從 MPU6050 讀取 14 bytes（加速度 6 + 溫度 2 + 角速度 6）
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(MPU6050_REG_ACCEL_XOUT_H);
  if (Wire.endTransmission(false) != 0) {
    Serial.println("[跌倒偵測] I2C 讀取請求失敗");
    return false;
  }

  uint8_t bytesReceived = Wire.requestFrom((uint8_t)MPU6050_ADDR, (uint8_t)14);
  if (bytesReceived != 14) {
    Serial.printf("[跌倒偵測] I2C 資料長度錯誤：期望 14，實際 %d\n", bytesReceived);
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
  FallResult result = {false, false, false, 0.0f, 0.0f};

  // 讀取 IMU 資料
  ImuData imuData;
  if (!fallReadImuData(imuData)) {
    return result; // 讀取失敗，不觸發警報
  }

  // ===== 第一階段：閾值判定 =====
  // 計算合成加速度大小（向量長度）
  float accelMag = sqrt(
    imuData.ax * imuData.ax +
    imuData.ay * imuData.ay +
    imuData.az * imuData.az
  );
  result.impactMagnitude = accelMag;

  // 更新計步器
  updateStepCounter(accelMag);

  // 計算合成角速度大小
  float gyroMag = sqrt(
    imuData.gx * imuData.gx +
    imuData.gy * imuData.gy +
    imuData.gz * imuData.gz
  );

  // 判斷是否超過跌倒閾值
  // 條件：加速度衝擊超過閾值 或 角速度急速變化超過閾值
  if (accelMag > FALL_THRESHOLD_G || gyroMag > FALL_GYRO_THRESHOLD_DPS) {
    result.thresholdTriggered = true;
    Serial.printf("[跌倒偵測] 閾值觸發！加速度=%.2fg，角速度=%.1f°/s\n",
                  accelMag, gyroMag);

    // ===== 第二階段：AI 模型確認 =====
    float confidence = runTfLiteInference(imuData);
    result.aiConfidence = confidence;

    if (confidence >= 0) {
      // AI 模型可用，以其結果為準
      result.aiConfirmed = (confidence >= TFLITE_CONFIDENCE_THRESHOLD);
      result.fallDetected = result.aiConfirmed;
      Serial.printf("[跌倒偵測] AI 推論結果：信心度=%.2f，%s\n",
                    confidence,
                    result.aiConfirmed ? "確認跌倒" : "非跌倒");
    } else {
      // AI 模型不可用，退回純閾值判定
      // 額外檢查：等待短暫時間後確認是否靜止（表示倒地不起）
      delay(500); // 短暫等待

      ImuData postData;
      if (fallReadImuData(postData)) {
        float postMag = sqrt(
          postData.ax * postData.ax +
          postData.ay * postData.ay +
          postData.az * postData.az
        );
        // 若衝擊後接近靜止（接近 1g），可能是跌倒後躺著
        float deviation = fabs(postMag - 1.0f);
        if (deviation < FALL_STILLNESS_THRESHOLD_G) {
          result.fallDetected = true;
          Serial.println("[跌倒偵測] 閾值模式：衝擊後靜止，判定為跌倒");
        } else {
          Serial.println("[跌倒偵測] 閾值模式：衝擊後仍在活動，非跌倒");
        }
      } else {
        // 讀取失敗，保守判定為跌倒
        result.fallDetected = true;
      }
    }
  }

  return result;
}

uint32_t fallGetStepCount() {
  return stepCount;
}

void fallResetStepCount() {
  stepCount = 0;
}
