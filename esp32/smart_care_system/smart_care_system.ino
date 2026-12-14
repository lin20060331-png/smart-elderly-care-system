/*
 * smart_care_system.ino - 智慧長照系統主程式
 * ESP32 Arduino 專案
 *
 * 功能概述：
 *   - GPS 即時定位追蹤（NEO-6M）
 *   - 跌倒偵測（MPU6050 50 Hz 取樣 + TFLite AI 模型，無模型時退回閾值演算法）
 *   - 心率血氧監測（MAX30102，每次迴圈非阻塞輪詢）
 *   - 電子圍欄越界警報（裝置端 LINE 即時提醒；雲端另依 App 設定的圍欄判斷）
 *   - Firebase Realtime Database 雲端資料同步
 *   - LINE Messaging API 緊急通知
 *
 * 主迴圈排程（全部非阻塞）：
 *   - 每次迴圈：餵入 GPS 序列資料、輪詢 MAX30102 FIFO
 *   - 每 IMU_SAMPLE_INTERVAL_MS（20 ms，50 Hz）：取樣 MPU6050 並執行跌倒偵測
 *   - 每 LOOP_INTERVAL_MS（1 秒）：WiFi 檢查、GPS / 健康結果、圍欄、Firebase 同步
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
 *   - TensorFlowLite_ESP32（僅在 fall_detection_model.h 存在時需要）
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
static unsigned long lastImuSampleMs     = 0;
static unsigned long lastGpsUpdateMs     = 0;
static unsigned long lastHealthUpdateMs  = 0;
static unsigned long lastFirebaseSyncMs  = 0;
static unsigned long lastLoopMs          = 0;
static unsigned long fallAlertMs         = 0; // 最近一次跌倒警報發出的時間（用於重新啟用偵測）

// ==================== 系統狀態 ====================
static bool imuReady          = false;
static bool wifiConnected     = false;
static bool firebaseConnected = false;
static bool fallAlertSent     = false; // 警報發出後 FALL_ALERT_REARM_MS 內不重複發送

// ==================== 最新感測器資料 ====================
static GpsData    currentGps    = {0.0, 0.0, 0.0, 0.0, 0, false};
static HealthData currentHealth = {0, 0, false, false};
static bool       currentFall   = false; // 回報至 latest.fallDetected，於重新啟用時清除

// ==================== 前向宣告 ====================
void initAllModules();
void handleWifi();
void handleImuSampling(unsigned long now);
void handleFallRearm(unsigned long now);
void handleGpsUpdate();
void handleHealthMonitor();
void handleGeofenceCheck();
void handleFirebaseSync();
uint64_t getEpochMs();
String getCurrentTimestamp();

// ======================================================
//  setup() - 系統初始化
// ======================================================
void setup() {
  // 初始化序列埠（除錯輸出）
  Serial.begin(115200);
  delay(1000);

  Serial.println("========================================");
  Serial.println("  智慧長照系統 v1.1");
  Serial.println("========================================");
  Serial.printf("  使用者 ID: %s\n", USER_ID);
  Serial.println("========================================\n");

  // 初始化所有模組
  initAllModules();

  unsigned long now = millis();
  lastImuSampleMs = now;
  lastLoopMs = now;

  Serial.println("\n[系統] 初始化完成，開始運行主迴圈\n");
}

// ======================================================
//  loop() - 主迴圈
// ======================================================
void loop() {
  unsigned long now = millis();

  // ===== 每次迴圈：持續餵入 GPS 資料、輪詢心率血氧感測器（皆非阻塞） =====
  gpsUpdate();
  healthMonitorUpdate();

  // ===== 50 Hz：IMU 取樣與跌倒偵測（不受 1 秒慢速排程限制） =====
  handleImuSampling(now);
  handleFallRearm(now);

  // ===== 慢速任務：每 LOOP_INTERVAL_MS 執行一次 =====
  if (now - lastLoopMs < LOOP_INTERVAL_MS) {
    return;
  }
  lastLoopMs = now;

  // 1. WiFi 連線維護（重連後重新啟動 NTP 與 Firebase）
  handleWifi();

  // 2. GPS 定位更新
  if (now - lastGpsUpdateMs >= GPS_UPDATE_INTERVAL_MS) {
    handleGpsUpdate();
    lastGpsUpdateMs = now;
  }

  // 3. 健康數據結果檢查（感測器本身已在每次迴圈輪詢）
  if (now - lastHealthUpdateMs >= HEALTH_UPDATE_INTERVAL_MS) {
    handleHealthMonitor();
    lastHealthUpdateMs = now;
  }

  // 4. 電子圍欄檢查
  handleGeofenceCheck();

  // 5. Firebase 雲端同步
  if (now - lastFirebaseSyncMs >= FIREBASE_SYNC_INTERVAL_MS) {
    handleFirebaseSync();
    lastFirebaseSyncMs = now;
  }
}

// ======================================================
//  模組初始化
// ======================================================
void initAllModules() {
  // ----- WiFi 連線 -----
  Serial.println("[系統] 正在初始化 WiFi...");
  wifiConnected = wifiInit();
  if (wifiConnected) {
    // 啟動 NTP 時間同步（背景進行，不阻塞）
    wifiInitTime();
  } else {
    Serial.println("[系統] WiFi 連線失敗，將在主迴圈中重試");
  }

  // ----- GPS 模組 -----
  Serial.println("[系統] 正在初始化 GPS...");
  gpsInit();

  // ----- 跌倒偵測（MPU6050 + TFLite） -----
  Serial.println("[系統] 正在初始化跌倒偵測...");
  imuReady = fallDetectionInit();
  if (!imuReady) {
    Serial.println("[系統] ⚠ MPU6050 初始化失敗，跌倒偵測功能不可用");
  } else {
    Serial.printf("[系統] 跌倒偵測模式：%s\n",
                  fallIsAiEnabled() ? "閾值篩選 + AI 確認" : "純閾值偵測");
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
}

// ======================================================
//  WiFi 連線維護
// ======================================================
void handleWifi() {
  wifiEnsureConnection(); // 非阻塞：未連線時依 WIFI_RECONNECT_INTERVAL_MS 重新發起連線

  bool connectedNow = wifiIsConnected();
  if (connectedNow && !wifiConnected) {
    // 斷線後重新連上：重新啟動 NTP 同步，並補做 Firebase 初始化
    Serial.printf("[系統] WiFi 已重新連線，IP: %s\n", wifiGetIP().c_str());
    wifiInitTime();
    if (!firebaseConnected) {
      firebaseConnected = firebaseInit();
    }
  } else if (!connectedNow && wifiConnected) {
    Serial.println("[系統] WiFi 連線中斷，將持續重試");
  }
  wifiConnected = connectedNow;
}

// ======================================================
//  IMU 取樣與跌倒偵測（50 Hz）
// ======================================================
void handleImuSampling(unsigned long now) {
  if (!imuReady) return;
  if (now - lastImuSampleMs < IMU_SAMPLE_INTERVAL_MS) return;

  // 維持固定取樣節拍；若曾被長時間阻塞（例如 HTTPS 請求），直接重新對齊，不補取樣
  if (now - lastImuSampleMs > 5UL * IMU_SAMPLE_INTERVAL_MS) {
    lastImuSampleMs = now;
  } else {
    lastImuSampleMs += IMU_SAMPLE_INTERVAL_MS;
  }

  FallResult result = fallDetect();
  if (!result.fallDetected || fallAlertSent) {
    return;
  }

  // ===== 偵測到跌倒，且目前未處於警報冷卻期 =====
  fallAlertSent = true;
  fallAlertMs = millis();
  currentFall = true;

  currentGps = gpsGetData(); // 取得最新定位
  String timestamp = getCurrentTimestamp();
  uint64_t epochMs = getEpochMs();

  Serial.println("╔══════════════════════════════════╗");
  Serial.println("║     ⚠ 跌倒偵測！已觸發警報      ║");
  Serial.println("╚══════════════════════════════════╝");
  Serial.printf("  衝擊力: %.2f g\n", result.impactMagnitude);
  if (result.aiConfidence >= 0.0f) {
    Serial.printf("  AI 信心度: %.2f\n", result.aiConfidence);
  } else {
    Serial.println("  AI 信心度: 未使用（閾值判定）");
  }

  // 發送 LINE 通知（跌倒警報不受節流限制）
  NotifyResult notifyRes = notifySendFallAlert(currentGps, timestamp);
  if (notifyRes != NOTIFY_OK) {
    Serial.printf("[通知] 跌倒警報發送失敗：%s\n",
                  notifyResultToString(notifyRes).c_str());
  }

  // 上傳跌倒事件到 Firebase（/users/{elderId}/fallEvents）
  if (wifiIsConnected() && !firebaseConnected) {
    firebaseConnected = firebaseInit();
  }
  if (firebaseConnected) {
    FirebaseStatus fbStatus = firebaseSendFallEvent(currentGps, result.aiConfidence, epochMs);
    if (fbStatus != FB_OK) {
      Serial.printf("[Firebase] 跌倒事件上傳失敗：%s\n",
                    firebaseStatusToString(fbStatus).c_str());
    }
  }
}

// ======================================================
//  跌倒警報重新啟用（使用專屬的 fallAlertMs 計時）
// ======================================================
void handleFallRearm(unsigned long now) {
  if (fallAlertSent && now - fallAlertMs >= FALL_ALERT_REARM_MS) {
    fallAlertSent = false;
    currentFall = false;
    Serial.println("[跌倒偵測] 警報冷卻結束，重新啟用跌倒警報");
  }
}

// ======================================================
//  GPS 更新處理
// ======================================================
void handleGpsUpdate() {
  currentGps = gpsGetData(); // 定位過期（> GPS_MAX_FIX_AGE_MS）時 isValid 為 false

  if (currentGps.isValid) {
    Serial.printf("[GPS] 位置: %.6f, %.6f | 衛星: %d | 速度: %.1f km/h\n",
                  currentGps.latitude, currentGps.longitude,
                  currentGps.satellites, currentGps.speed);
  } else {
    Serial.println("[GPS] 等待定位中（或定位已過期）...");
  }
}

// ======================================================
//  健康監測處理
// ======================================================
void handleHealthMonitor() {
  currentHealth = healthMonitorRead();

  if (!currentHealth.isValid) {
    Serial.println("[健康] 尚無有效量測（請確認手指已放在感測器上）");
    return;
  }

  Serial.printf("[健康] 心率: %d bpm | 血氧: %d%%\n",
                currentHealth.heartRate, currentHealth.spO2);

  if (!currentHealth.isAbnormal) return;

  Serial.println("[健康] ⚠ 偵測到異常數值！");
  Serial.print(healthGetAlertMessage(currentHealth));
  String timestamp = getCurrentTimestamp();

  // 心率與血氧分開節流（同類型 5 分鐘最多一次）
  if (healthIsHeartRateAbnormal(currentHealth)) {
    String msg = (currentHealth.heartRate < HEART_RATE_MIN)
                   ? "⚠ 心率過低：" + String(currentHealth.heartRate) + " bpm"
                   : "⚠ 心率過高：" + String(currentHealth.heartRate) + " bpm";
    msg += "（正常範圍 " + String(HEART_RATE_MIN) + "–" + String(HEART_RATE_MAX) + " bpm）";
    NotifyResult res = notifySendHealthAlert(NOTIFY_ALERT_HEART_RATE, msg, currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 心率警報發送失敗：%s\n", notifyResultToString(res).c_str());
    }
  }

  if (healthIsSpO2Low(currentHealth)) {
    String msg = "⚠ 血氧過低：" + String(currentHealth.spO2) + "%（警戒值 " +
                 String(SPO2_ALERT_THRESHOLD) + "%）";
    NotifyResult res = notifySendHealthAlert(NOTIFY_ALERT_SPO2, msg, currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 血氧警報發送失敗：%s\n", notifyResultToString(res).c_str());
    }
  }
  // 雲端警報由 Cloud Functions 依 healthData 產生，裝置不再寫入 /alerts
}

// ======================================================
//  電子圍欄檢查（僅在「圍欄內 → 圍欄外」轉換時提醒）
// ======================================================
void handleGeofenceCheck() {
  static GeofenceStatus prevStatus = GEO_GPS_INVALID;

  // 僅在 GPS 有效時檢查；GPS 失效不改變上次狀態
  if (!currentGps.isValid) return;

  GeofenceStatus status = geofenceCheck(currentGps);

  if (status == GEO_OUTSIDE && prevStatus == GEO_INSIDE) {
    String timestamp = getCurrentTimestamp();
    double dist = geofenceGetDistanceFromCenter(currentGps);

    Serial.printf("[圍欄] ⚠ 使用者越界！距中心 %.0f 公尺\n", dist);

    // 發送越界通知（同類型 5 分鐘最多一次）；雲端警報由 Cloud Functions 依 location 判斷
    NotifyResult res = notifySendGeofenceAlert(currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 圍欄警報發送失敗：%s\n", notifyResultToString(res).c_str());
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

  FirebaseStatus fbStatus = firebaseSyncData(
    currentGps,
    currentHealth,
    fallGetStepCount(),
    currentFall,
    getEpochMs()   // 0 表示時間未同步，timestamp 欄位將省略
  );

  if (fbStatus != FB_OK) {
    Serial.printf("[Firebase] 同步失敗：%s\n",
                  firebaseStatusToString(fbStatus).c_str());
  }
}

// ======================================================
//  取得 Unix 時間（毫秒）：優先 NTP，其次 GPS；皆不可用時回傳 0
// ======================================================
uint64_t getEpochMs() {
  uint64_t ms = wifiGetEpochMs();
  if (ms > 0) return ms;
  return gpsGetEpochMs();
}

// ======================================================
//  取得可讀時間字串（UTC+8），供 LINE 訊息與序列埠使用
// ======================================================
String getCurrentTimestamp() {
  // 優先使用 NTP 時間
  if (wifiIsTimeSynced()) {
    return wifiGetFormattedTime();
  }

  // 其次使用 GPS 時間（已換算為相同時區）
  String gpsTime = gpsGetTimestamp();
  if (gpsTime.length() > 0) {
    return gpsTime;
  }

  // 都不可用時使用開機後經過的秒數
  return "開機後 " + String(millis() / 1000UL) + " 秒（時間未同步）";
}
