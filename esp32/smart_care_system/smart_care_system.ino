/*
 * smart_care_system.ino - 智慧長照系統主程式（ESP32）
 *
 * 功能：GPS 定位（NEO-6M）、跌倒偵測（MPU6050 + TFLite，沒有模型時用閾值判斷）、
 * 心率血氧（MAX30102）、電子圍欄、Firebase RTDB 同步、LINE 通知
 *
 * 架構：
 *   sensorTask（獨立 FreeRTOS 任務，50 Hz）：讀 MPU6050、輪詢 MAX30102、讀 GPS 序列資料
 *   loop()：WiFi、Firebase（含下載 App 設定的圍欄）、LINE 等網路工作
 * 兩邊分開是因為 HTTPS 請求一次會卡 1~3 秒，放在同一個迴圈裡會讓跌倒偵測和心率取樣中斷。
 * 感測器模組的資料用 sensorMutex 保護，跌倒事件用 queue 交給 loop() 處理。
 *
 * 接線：
 *   GPS NEO-6M:  TX→GPIO16, RX→GPIO17
 *   MPU6050:     SDA→GPIO21, SCL→GPIO22
 *   MAX30102:    SDA→GPIO21, SCL→GPIO22（和 MPU6050 共用 I2C）
 *
 * 函式庫：TinyGPS++、SparkFun MAX3010x、Firebase ESP32 Client、ArduinoJson、
 *        TensorFlowLite_ESP32（有 fall_detection_model.h 時才需要）
 */

#include "config.h"
#include "gps_module.h"
#include "fall_detection.h"
#include "health_monitor.h"
#include "wifi_manager.h"
#include "firebase_sync.h"
#include "notification.h"
#include "geofence.h"

// 時間控制
static unsigned long lastGpsUpdateMs    = 0;
static unsigned long lastHealthUpdateMs = 0;
static unsigned long lastFirebaseSyncMs = 0;
static unsigned long lastGeofenceFetchMs = 0;
static unsigned long lastLoopMs         = 0;
static unsigned long fallAlertMs        = 0; // 上次跌倒警報的時間

// 系統狀態
static bool imuReady          = false;
static bool healthReady       = false;
static bool wifiConnected     = false;
static bool firebaseConnected = false;
static bool deviceRegistered  = false; // 配對碼是否已寫入 /device
static bool geofenceChanged   = false; // 圍欄設定剛更新，重新判斷內外狀態
static bool fallAlertSent     = false; // 警報後 FALL_ALERT_REARM_MS 內不重複發送

// 最新資料（只在 loop() 使用）
static GpsData    currentGps    = {0.0, 0.0, 0.0, 0.0, 0, false};
static HealthData currentHealth = {0, 0, false, false};
static bool       currentFall   = false; // 回報到 latest.fallDetected，重新啟用時清除

// 感測器任務
static SemaphoreHandle_t sensorMutex = nullptr;
static QueueHandle_t     fallQueue   = nullptr;
static TaskHandle_t      sensorTaskHandle = nullptr;

void initAllModules();
void sensorTask(void *param);
void handleWifi();
void handleFallEvent(unsigned long now);
void handleFallRearm(unsigned long now);
void handleGpsUpdate();
void handleHealthMonitor();
void handleGeofenceCheck();
void handleGeofenceSync();
bool ensureFirebase();
void handleFirebaseSync();
uint64_t getEpochMs();
String getCurrentTimestamp();

// 讀取感測器模組資料時要先上鎖（sensorTask 會同時寫入）
static void lockSensors()   { xSemaphoreTake(sensorMutex, portMAX_DELAY); }
static void unlockSensors() { xSemaphoreGive(sensorMutex); }

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.printf("智慧長照系統 v1.2  使用者 ID: %s\n\n", USER_ID);

  sensorMutex = xSemaphoreCreateMutex();
  fallQueue = xQueueCreate(4, sizeof(FallResult));

  initAllModules();

  // 感測器任務放在 core 1、優先權比 loop()（1）高，網路卡住時仍能準時取樣
  xTaskCreatePinnedToCore(sensorTask, "sensors", SENSOR_TASK_STACK, nullptr,
                          SENSOR_TASK_PRIORITY, &sensorTaskHandle, 1);

  lastLoopMs = millis();
  Serial.println("[系統] 初始化完成\n");
}

void loop() {
  unsigned long now = millis();

  // 跌倒事件要馬上處理，不等 1 秒的排程
  handleFallEvent(now);
  handleFallRearm(now);

  if (now - lastLoopMs < LOOP_INTERVAL_MS) {
    delay(5);
    return;
  }
  lastLoopMs = now;

  handleWifi();

  if (now - lastGpsUpdateMs >= GPS_UPDATE_INTERVAL_MS) {
    handleGpsUpdate();
    lastGpsUpdateMs = now;
  }

  if (now - lastHealthUpdateMs >= HEALTH_UPDATE_INTERVAL_MS) {
    handleHealthMonitor();
    lastHealthUpdateMs = now;
  }

  if (lastGeofenceFetchMs == 0 || now - lastGeofenceFetchMs >= GEOFENCE_FETCH_INTERVAL_MS) {
    handleGeofenceSync();
    lastGeofenceFetchMs = now;
  }

  handleGeofenceCheck();

  if (now - lastFirebaseSyncMs >= FIREBASE_SYNC_INTERVAL_MS) {
    handleFirebaseSync();
    lastFirebaseSyncMs = now;
  }
}

// 感測器任務：固定 50 Hz（和模型訓練的取樣率相同）
void sensorTask(void *param) {
  const TickType_t period = pdMS_TO_TICKS(IMU_SAMPLE_INTERVAL_MS);
  TickType_t lastWake = xTaskGetTickCount();

  for (;;) {
    FallResult result = {false, false, false, 0.0f, -1.0f};

    lockSensors();
    gpsUpdate();
    if (healthReady) healthMonitorUpdate();
    if (imuReady) result = fallDetect();
    unlockSensors();

    if (result.fallDetected) {
      // queue 滿了就丟掉：表示 loop() 還沒處理完上一個跌倒事件
      xQueueSend(fallQueue, &result, 0);
    }

    vTaskDelayUntil(&lastWake, period);
  }
}

void initAllModules() {
  Serial.println("[系統] 初始化 WiFi...");
  wifiConnected = wifiInit();
  if (wifiConnected) {
    wifiInitTime(); // NTP 在背景同步
  } else {
    Serial.println("[系統] WiFi 連線失敗，之後會在主迴圈重試");
  }

  gpsInit();

  imuReady = fallDetectionInit();
  if (!imuReady) {
    Serial.println("[系統] MPU6050 初始化失敗，跌倒偵測無法使用");
  } else {
    Serial.printf("[系統] 跌倒偵測模式：%s\n",
                  fallIsAiEnabled() ? "閾值篩選 + AI 確認" : "只用閾值判斷");
  }

  healthReady = healthMonitorInit();
  if (!healthReady) {
    Serial.println("[系統] MAX30102 初始化失敗，心率血氧無法使用");
  }

  if (wifiConnected) {
    ensureFirebase();
  }

  notificationInit();
  geofenceInit();
}

void handleWifi() {
  wifiEnsureConnection();

  bool connectedNow = wifiIsConnected();
  if (connectedNow && !wifiConnected) {
    // 斷線後重新連上：重新同步 NTP，必要時補做 Firebase 初始化
    Serial.printf("[系統] WiFi 已重新連線，IP: %s\n", wifiGetIP().c_str());
    wifiInitTime();
    ensureFirebase();
  } else if (!connectedNow && wifiConnected) {
    Serial.println("[系統] WiFi 斷線，持續重試中");
  }
  wifiConnected = connectedNow;
}

void handleFallEvent(unsigned long now) {
  FallResult result;
  if (xQueueReceive(fallQueue, &result, 0) != pdTRUE) return;
  if (fallAlertSent) return; // 冷卻期間不重複通知

  fallAlertSent = true;
  fallAlertMs = now;
  currentFall = true;

  lockSensors();
  currentGps = gpsGetData();
  unlockSensors();
  String timestamp = getCurrentTimestamp();
  uint64_t epochMs = getEpochMs();

  Serial.println("[跌倒偵測] *** 偵測到跌倒，發出警報 ***");
  Serial.printf("  衝擊力: %.2f g\n", result.impactMagnitude);
  if (result.aiConfidence >= 0.0f) {
    Serial.printf("  AI 信心度: %.2f\n", result.aiConfidence);
  } else {
    Serial.println("  AI 信心度: 未使用（閾值判斷）");
  }

  // LINE 通知（跌倒警報不受節流限制）
  NotifyResult notifyRes = notifySendFallAlert(currentGps, timestamp);
  if (notifyRes != NOTIFY_OK) {
    Serial.printf("[通知] 跌倒警報發送失敗：%s\n", notifyResultToString(notifyRes).c_str());
  }

  // 上傳到 /users/{elderId}/fallEvents
  if (ensureFirebase()) {
    FirebaseStatus fbStatus = firebaseSendFallEvent(currentGps, result.aiConfidence, epochMs);
    if (fbStatus != FB_OK) {
      Serial.printf("[Firebase] 跌倒事件上傳失敗：%s\n", firebaseStatusToString(fbStatus).c_str());
    }
  }
}

void handleFallRearm(unsigned long now) {
  if (fallAlertSent && now - fallAlertMs >= FALL_ALERT_REARM_MS) {
    fallAlertSent = false;
    currentFall = false;
    Serial.println("[跌倒偵測] 冷卻結束，重新啟用跌倒警報");
  }
}

void handleGpsUpdate() {
  lockSensors();
  currentGps = gpsGetData(); // 定位超過 GPS_MAX_FIX_AGE_MS 沒更新時 isValid 為 false
  unlockSensors();

  if (currentGps.isValid) {
    Serial.printf("[GPS] 位置: %.6f, %.6f | 衛星: %d | 速度: %.1f km/h\n",
                  currentGps.latitude, currentGps.longitude,
                  currentGps.satellites, currentGps.speed);
  } else {
    Serial.println("[GPS] 等待定位中");
  }
}

void handleHealthMonitor() {
  lockSensors();
  currentHealth = healthMonitorRead();
  unlockSensors();

  if (!currentHealth.isValid) {
    Serial.println("[健康] 目前沒有有效量測（手指有放在感測器上嗎？）");
    return;
  }

  Serial.printf("[健康] 心率: %d bpm | 血氧: %d%%\n",
                currentHealth.heartRate, currentHealth.spO2);

  if (!currentHealth.isAbnormal) return;

  Serial.print("[健康] 數值異常：");
  Serial.print(healthGetAlertMessage(currentHealth));
  String timestamp = getCurrentTimestamp();

  // 心率和血氧分開節流（同類型 5 分鐘最多一次）
  if (healthIsHeartRateAbnormal(currentHealth)) {
    String msg = (currentHealth.heartRate < HEART_RATE_MIN)
                   ? "心率過低：" + String(currentHealth.heartRate) + " bpm"
                   : "心率過高：" + String(currentHealth.heartRate) + " bpm";
    msg += "（正常範圍 " + String(HEART_RATE_MIN) + "–" + String(HEART_RATE_MAX) + " bpm）";
    NotifyResult res = notifySendHealthAlert(NOTIFY_ALERT_HEART_RATE, msg, currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 心率警報發送失敗：%s\n", notifyResultToString(res).c_str());
    }
  }

  if (healthIsSpO2Low(currentHealth)) {
    String msg = "血氧過低：" + String(currentHealth.spO2) + "%（警戒值 " +
                 String(SPO2_ALERT_THRESHOLD) + "%）";
    NotifyResult res = notifySendHealthAlert(NOTIFY_ALERT_SPO2, msg, currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 血氧警報發送失敗：%s\n", notifyResultToString(res).c_str());
    }
  }
  // 雲端的警報由 Cloud Functions 根據 healthData 產生，裝置不寫 /alerts
}

// Firebase 初始化，第一次成功時順便登記配對碼
bool ensureFirebase() {
  if (!wifiIsConnected()) return false;
  if (!firebaseConnected) {
    firebaseConnected = firebaseInit();
  }
  if (firebaseConnected && !deviceRegistered) {
    deviceRegistered = (firebaseRegisterDevice() == FB_OK);
  }
  return firebaseConnected;
}

// 下載 App 設定的圍欄，有變動才套用
void handleGeofenceSync() {
  static GeofenceZone lastZones[GEOFENCE_MAX_ZONES];
  static int lastCount = -1;

  if (!ensureFirebase()) return; // 連不上就繼續用目前的圍欄

  GeofenceZone zones[GEOFENCE_MAX_ZONES];
  int count = firebaseFetchGeofences(zones, GEOFENCE_MAX_ZONES);
  if (count < 0) return;

  bool changed = (count != lastCount);
  for (int i = 0; !changed && i < count; i++) {
    changed = zones[i].lat != lastZones[i].lat || zones[i].lng != lastZones[i].lng ||
              zones[i].radiusM != lastZones[i].radiusM;
  }
  if (!changed) return;

  Serial.println("[圍欄] 已套用 App 的圍欄設定");
  geofenceSetZones(zones, count);
  for (int i = 0; i < count; i++) lastZones[i] = zones[i];
  lastCount = count;
  geofenceChanged = true;
}

// 只在「圍欄內 → 圍欄外」的時候通知
void handleGeofenceCheck() {
  static GeofenceStatus prevStatus = GEO_GPS_INVALID;

  if (!currentGps.isValid) return; // GPS 失效時保留上一次的狀態

  if (geofenceChanged) {
    // 圍欄剛換過：重新記錄目前狀態，不拿舊圍欄的狀態來比
    prevStatus = GEO_GPS_INVALID;
    geofenceChanged = false;
  }

  GeofenceStatus status = geofenceCheck(currentGps);

  if (status == GEO_OUTSIDE && prevStatus == GEO_INSIDE) {
    String timestamp = getCurrentTimestamp();
    double dist = geofenceGetDistanceFromCenter(currentGps);
    Serial.printf("[圍欄] 使用者離開安全範圍，距中心 %.0f 公尺\n", dist);

    NotifyResult res = notifySendGeofenceAlert(currentGps, timestamp);
    if (res != NOTIFY_OK && res != NOTIFY_THROTTLED) {
      Serial.printf("[通知] 圍欄警報發送失敗：%s\n", notifyResultToString(res).c_str());
    }
  }

  prevStatus = status;
}

void handleFirebaseSync() {
  if (!wifiIsConnected()) {
    Serial.println("[Firebase] WiFi 未連線，跳過同步");
    return;
  }

  if (!ensureFirebase()) return;

  lockSensors();
  uint32_t steps = fallGetStepCount();
  unlockSensors();

  FirebaseStatus fbStatus = firebaseSyncData(
    currentGps,
    currentHealth,
    steps,
    currentFall,
    getEpochMs() // 0 = 時間還沒同步，timestamp 欄位會省略
  );

  if (fbStatus != FB_OK) {
    Serial.printf("[Firebase] 同步失敗：%s\n", firebaseStatusToString(fbStatus).c_str());
  }
}

// Unix 時間（毫秒）：先用 NTP，沒有再用 GPS，都沒有回傳 0
uint64_t getEpochMs() {
  uint64_t ms = wifiGetEpochMs();
  if (ms > 0) return ms;

  lockSensors();
  ms = gpsGetEpochMs();
  unlockSensors();
  return ms;
}

// 給 LINE 訊息和序列埠用的時間字串（UTC+8）
String getCurrentTimestamp() {
  if (wifiIsTimeSynced()) {
    return wifiGetFormattedTime();
  }

  lockSensors();
  String gpsTime = gpsGetTimestamp(); // 已換成同一個時區
  unlockSensors();
  if (gpsTime.length() > 0) {
    return gpsTime;
  }

  return "開機後 " + String(millis() / 1000UL) + " 秒（時間未同步）";
}
