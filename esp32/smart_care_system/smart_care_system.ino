/*
 * smart_care_system.ino - 智慧長照系統主程式
 * ESP32 Arduino 專案
 *
 * 功能概述：
 *   - GPS 即時定位追蹤（NEO-6M）
 *   - 跌倒偵測（MPU6050 + TFLite AI 模型）
 *   - 心率血氧監測（MAX30102）
 *   - 電子圍欄越界警報
 *   - Firebase 雲端資料同步
 *   - LINE Notify 緊急通知
 *
 * 硬體接線：
 *   GPS NEO-6M:  TX→GPIO16(RX2), RX→GPIO17(TX2)
 *   MPU6050:     SDA→GPIO21, SCL→GPIO22
 *   MAX30102:    SDA→GPIO21, SCL→GPIO22（同一 I2C 匯流排）
 *
 * 所需函式庫：
 *   - TinyGPS++
 *   - SparkFun MAX3010x Sensor Library
 *   - Firebase ESP32 Client
 *   - ArduinoJson
 *   - TensorFlowLite_ESP32
 */

#include "config.h"
#include "gps_module.h"
#include "fall_detection.h"
#include "health_monitor.h"
#include "wifi_manager.h"
#include "firebase_sync.h"
#include "notification.h"
#include "geofence.h"

// ==================== 時間控制變數 ====================
static unsigned long lastGpsUpdateMs     = 0;
static unsigned long lastHealthUpdateMs  = 0;
static unsigned long lastFirebaseSyncMs  = 0;
static unsigned long lastLoopMs          = 0;

// ==================== 系統狀態 ====================
static bool systemReady       = false;
static bool wifiConnected     = false;
static bool firebaseConnected = false;
static bool fallAlertSent     = false; // 避免重複發送跌倒警報

// ==================== 最新感測器資料 ====================
static GpsData    currentGps    = {0, 0, 0, 0, 0, false};
static HealthData currentHealth = {0, 0, false, false};
static bool       currentFall   = false;

// ==================== 前向宣告 ====================
void initAllModules();
void handleGpsUpdate();
void handleFallDetection();
void handleHealthMonitor();
void handleGeofenceCheck();
void handleFirebaseSync();
String getCurrentTimestamp();
void printSystemStatus();

// ======================================================
//  setup() - 系統初始化
// ======================================================
void setup() {
  // 初始化序列埠（除錯輸出）
  Serial.begin(115200);
  delay(1000);

  Serial.println("========================================");
  Serial.println("  智慧長照系統 v1.0");
  Serial.println("  Smart Elderly Care System");
  Serial.println("========================================");
  Serial.printf("  使用者 ID: %s\n", USER_ID);
  Serial.println("========================================\n");

  // 初始化所有模組
  initAllModules();

  Serial.println("\n[系統] 初始化完成，開始運行主迴圈\n");
}

// ======================================================
//  loop() - 主迴圈
// ======================================================
void loop() {
  unsigned long now = millis();

  // 主迴圈頻率控制
  if (now - lastLoopMs < LOOP_INTERVAL_MS) {
    // 即使未到更新時間，仍需持續餵入 GPS 序列資料
    gpsUpdate();
    return;
  }
  lastLoopMs = now;

  // ===== 1. 確保 WiFi 連線 =====
  wifiEnsureConnection();

  // ===== 2. GPS 定位更新 =====
  if (now - lastGpsUpdateMs >= GPS_UPDATE_INTERVAL_MS) {
    handleGpsUpdate();
    lastGpsUpdateMs = now;
  }

  // ===== 3. 跌倒偵測（每次迴圈都執行，需即時性） =====
  handleFallDetection();

  // ===== 4. 健康數據更新 =====
  if (now - lastHealthUpdateMs >= HEALTH_UPDATE_INTERVAL_MS) {
    handleHealthMonitor();
    lastHealthUpdateMs = now;
  }

  // ===== 5. 電子圍欄檢查 =====
  handleGeofenceCheck();

  // ===== 6. Firebase 雲端同步 =====
  if (now - lastFirebaseSyncMs >= FIREBASE_SYNC_INTERVAL_MS) {
    handleFirebaseSync();
    lastFirebaseSyncMs = now;
  }

  // 持續餵入 GPS 資料
  gpsUpdate();
}

// ======================================================
//  模組初始化
// ======================================================
void initAllModules() {
  // ----- WiFi 連線 -----
  Serial.println("[系統] 正在初始化 WiFi...");
  wifiConnected = wifiInit();
  if (wifiConnected) {
    // 同步 NTP 時間
    wifiInitTime();
  } else {
    Serial.println("[系統] WiFi 連線失敗，將在主迴圈中重試");
  }

  // ----- GPS 模組 -----
  Serial.println("[系統] 正在初始化 GPS...");
  gpsInit();

  // ----- 跌倒偵測（MPU6050 + TFLite） -----
  Serial.println("[系統] 正在初始化跌倒偵測...");
  if (!fallDetectionInit()) {
    Serial.println("[系統] ⚠ MPU6050 初始化失敗，跌倒偵測功能不可用");
  }

  // ----- 健康監測（MAX30102） -----
  Serial.println("[系統] 正在初始化健康監測...");
  if (!healthMonitorInit()) {
    Serial.println("[系統] ⚠ MAX30102 初始化失敗，健康監測功能不可用");
  }

  // ----- Firebase 連線 -----
  if (wifiConnected) {
    Serial.println("[系統] 正在初始化 Firebase...");
    firebaseConnected = firebaseInit();
  }

  // ----- 通知模組 -----
  Serial.println("[系統] 正在初始化通知模組...");
  notificationInit();

  // ----- 電子圍欄 -----
  Serial.println("[系統] 正在初始化電子圍欄...");
  geofenceInit();

  systemReady = true;
}

// ======================================================
//  GPS 更新處理
// ======================================================
void handleGpsUpdate() {
  gpsUpdate(); // 確保資料已解析
  currentGps = gpsGetData();

  if (currentGps.isValid) {
    Serial.printf("[GPS] 位置: %.6f, %.6f | 衛星: %d | 速度: %.1f km/h\n",
                  currentGps.latitude, currentGps.longitude,
                  currentGps.satellites, currentGps.speed);
  } else {
    Serial.println("[GPS] 等待定位中...");
  }
}

// ======================================================
//  跌倒偵測處理
// ======================================================
void handleFallDetection() {
  FallResult result = fallDetect();

  if (result.fallDetected && !fallAlertSent) {
    // 偵測到跌倒且尚未發送警報
    currentFall = true;
    fallAlertSent = true;

    String timestamp = getCurrentTimestamp();

    Serial.println("╔══════════════════════════════════╗");
    Serial.println("║     ⚠ 跌倒偵測！已觸發警報      ║");
    Serial.println("╚══════════════════════════════════╝");
    Serial.printf("  衝擊力: %.2f g\n", result.impactMagnitude);
    Serial.printf("  AI 信心度: %.2f\n", result.aiConfidence);

    // 發送 LINE 通知
    NotifyResult notifyRes = notifySendFallAlert(currentGps, timestamp);
    if (notifyRes != NOTIFY_OK) {
      Serial.printf("[通知] 跌倒警報發送失敗：%s\n",
                    notifyResultToString(notifyRes).c_str());
    }

    // 上傳警報到 Firebase
    if (firebaseConnected) {
      String alertMsg = "衝擊力=" + String(result.impactMagnitude, 2) + "g";
      if (result.aiConfidence >= 0) {
        alertMsg += "，AI信心度=" + String(result.aiConfidence, 2);
      }
      firebaseSendAlert("fall", alertMsg, currentGps, timestamp);
    }

    // 5 秒後重置警報狀態（允許偵測下一次跌倒）
    // 使用非阻塞方式在後續迴圈中重置
  } else if (!result.fallDetected) {
    currentFall = false;
    // 一段時間後重置警報標記
    if (fallAlertSent && millis() - lastLoopMs > 30000) {
      fallAlertSent = false;
    }
  }
}

// ======================================================
//  健康監測處理
// ======================================================
void handleHealthMonitor() {
  currentHealth = healthMonitorRead();

  if (currentHealth.isValid) {
    Serial.printf("[健康] 心率: %d bpm | 血氧: %d%%\n",
                  currentHealth.heartRate, currentHealth.spO2);

    // 檢查是否異常
    if (currentHealth.isAbnormal) {
      String alertMsg = healthGetAlertMessage(currentHealth);
      String timestamp = getCurrentTimestamp();

      Serial.println("[健康] ⚠ 偵測到異常數值！");
      Serial.println(alertMsg);

      // 發送健康異常通知
      notifySendHealthAlert(alertMsg, currentGps, timestamp);

      // 上傳警報到 Firebase
      if (firebaseConnected) {
        firebaseSendAlert("health", alertMsg, currentGps, timestamp);
      }
    }
  }
}

// ======================================================
//  電子圍欄檢查
// ======================================================
void handleGeofenceCheck() {
  // 僅在 GPS 有效時檢查
  if (!currentGps.isValid) return;

  static GeofenceStatus prevStatus = GEO_GPS_INVALID;
  GeofenceStatus status = geofenceCheck(currentGps);

  // 當狀態從「安全」變為「越界」時觸發警報
  if (status == GEO_OUTSIDE && prevStatus != GEO_OUTSIDE) {
    String timestamp = getCurrentTimestamp();
    double dist = geofenceGetDistanceFromCenter(currentGps);

    Serial.printf("[圍欄] ⚠ 使用者越界！距中心 %.0f 公尺\n", dist);

    // 發送越界通知
    notifySendGeofenceAlert(currentGps, timestamp);

    // 上傳警報到 Firebase
    if (firebaseConnected) {
      String alertMsg = "距離安全區域中心 " + String(dist, 0) + " 公尺";
      firebaseSendAlert("geofence", alertMsg, currentGps, timestamp);
    }
  }

  prevStatus = status;
}

// ======================================================
//  Firebase 資料同步
// ======================================================
void handleFirebaseSync() {
  if (!wifiIsConnected()) {
    Serial.println("[Firebase] WiFi 未連線，跳過同步");
    return;
  }

  // 若 Firebase 尚未初始化，嘗試初始化
  if (!firebaseConnected) {
    firebaseConnected = firebaseInit();
    if (!firebaseConnected) return;
  }

  String timestamp = getCurrentTimestamp();
  uint32_t steps = fallGetStepCount();

  FirebaseStatus fbStatus = firebaseSyncData(
    currentGps,
    currentHealth,
    steps,
    currentFall,
    timestamp
  );

  if (fbStatus != FB_OK) {
    Serial.printf("[Firebase] 同步失敗：%s\n",
                  firebaseStatusToString(fbStatus).c_str());
  }
}

// ======================================================
//  取得目前時間戳
// ======================================================
String getCurrentTimestamp() {
  // 優先使用 NTP 時間
  String ntpTime = wifiGetFormattedTime();
  if (ntpTime != "時間未同步") {
    return ntpTime;
  }

  // 其次使用 GPS 時間
  String gpsTime = gpsGetTimestamp();
  if (gpsTime.length() > 0) {
    return gpsTime;
  }

  // 都不可用時使用 millis() 的相對時間
  unsigned long sec = millis() / 1000;
  char buf[24];
  snprintf(buf, sizeof(buf), "uptime:%lu秒", sec);
  return String(buf);
}
