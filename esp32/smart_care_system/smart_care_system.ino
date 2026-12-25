/*
 * smart_care_system.ino - 智慧長照系統主程式（ESP32）
 *
 * 檔案分工（同一個資料夾，Arduino IDE 會一起編譯）：
 *   config.h          所有設定：功能開關、WiFi/Firebase/LINE 帳號、腳位、閾值
 *   fall_detection.*  MPU6050 讀取、跌倒偵測（閾值 + TFLite AI）、計步
 *   alarm.*           按鈕、蜂鳴器、LED：長按求救、跌倒後倒數可取消
 *   health_monitor.*  MAX30102 心率血氧（ENABLE_HEALTH）
 *   location.*        NEO-6M GPS 與電子圍欄（ENABLE_GPS）
 *   network.*         WiFi、校時、Firebase、LINE（ENABLE_WIFI / ENABLE_FIREBASE / ENABLE_LINE）
 *
 * 執行架構：
 *   sensorTask（FreeRTOS 任務，每 20 ms）：讀感測器、跌倒偵測、按鈕與蜂鳴器
 *   loop()：處理事件（求救、跌倒）、每秒做一次網路與上傳
 *   兩邊分開是因為一次 HTTPS 請求會卡 1~3 秒，放在一起會讓跌倒偵測和按鈕失靈。
 *
 * 接線（ENABLE_* 關掉的不用接）：
 *   MPU6050   VCC→3V3, GND→GND, SDA→GPIO21, SCL→GPIO22
 *   按鈕      一腳→GPIO27，另一腳→GND
 *   蜂鳴器    +→GPIO26，-→GND（無源、有源都可以，見 config.h 的 BUZZER_PASSIVE）
 *   LED       GPIO25→220Ω 電阻→LED→GND
 *   MAX30102  VIN→3V3, GND→GND, SDA→GPIO21, SCL→GPIO22（和 MPU6050 共用）
 *   NEO-6M    VCC→3V3, GND→GND, TX→GPIO16, RX→GPIO17
 */

#include "config.h"
#include "fall_detection.h"
#include "alarm.h"
#include "health_monitor.h"
#include "location.h"
#include "network.h"

// sensorTask 交給 loop() 的事件
struct DeviceEvent {
  AlarmEvent type;
  float aiConfidence;     // 跌倒時的 AI 信心度，-1 表示閾值判斷
  float impactG;          // 跌倒時的最大衝擊（g）
};

static SemaphoreHandle_t sensorMutex = nullptr;
static QueueHandle_t eventQueue = nullptr;
static volatile bool testFallRequest = false;  // 序列埠輸入 f 時設為 true

static bool imuReady = false;
static bool healthReady = false;

// 只在 loop() 使用
static GpsData currentGps = {0.0, 0.0, 0.0, 0.0, 0, false};
static HealthData currentHealth = {0, 0, false, false};
static bool currentFall = false;            // 回報到 latest.fallDetected
static unsigned long fallFlagMs = 0;
static bool geofenceChanged = false;

static void lockSensors() { xSemaphoreTake(sensorMutex, portMAX_DELAY); }
static void unlockSensors() { xSemaphoreGive(sensorMutex); }

void sensorTask(void *param);
void handleEvent(const DeviceEvent &event);
void handleHealthMonitor();
bool handleLiveMotion();
bool handleAiSwitch(bool &changed);
void handleGeofenceSync();
void handleGeofenceCheck();
void printSensorData();
uint64_t getEpochMs();
String getTimestamp();
void reportNet(const char *what, NetResult result);

// =====================================================================

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.printf("\n智慧長照系統 v%s  使用者 %s\n\n", FIRMWARE_VERSION, USER_ID);

  sensorMutex = xSemaphoreCreateMutex();
  eventQueue = xQueueCreate(4, sizeof(DeviceEvent));

  alarmInit();

  imuReady = fallDetectionInit();
  if (imuReady) {
    Serial.printf("[系統] 跌倒偵測：%s\n", fallIsAiEnabled() ? "閾值 + AI 模型" : "只用閾值");
  } else {
    Serial.println("[系統] 找不到 MPU6050，跌倒偵測無法使用（檢查 SDA→21、SCL→22、3V3、GND）");
  }

  healthReady = healthMonitorInit();
  gpsInit();
  geofenceInit();
  networkInit();

  // 感測器任務放在 core 1、優先權比 loop() 高，網路卡住時照樣準時取樣
  xTaskCreatePinnedToCore(sensorTask, "sensors", SENSOR_TASK_STACK, nullptr,
                          SENSOR_TASK_PRIORITY, nullptr, 1);

  Serial.println("[系統] 初始化完成");
#if ENABLE_BUTTON
  Serial.printf("[系統] 長按按鈕 %d 秒可以求救\n", SOS_LONG_PRESS_MS / 1000);
#endif
#if DEBUG_SERIAL_COMMANDS
  Serial.println("[系統] 測試：在序列埠輸入 f 可模擬一次跌倒");
#endif
  Serial.println();
}

void loop() {
  static unsigned long lastTickMs = 0, lastGpsMs = 0, lastHealthMs = 0;
  static unsigned long lastGeofenceFetchMs = 0, lastSyncMs = 0, lastPrintMs = 0;
  static bool firstGeofenceFetch = true;
#if ENABLE_WIFI && ENABLE_FIREBASE
  static unsigned long lastMotionMs = 0, motionWaitMs = 0, lastControlMs = 0, controlWaitMs = 0;
#endif

#if DEBUG_SERIAL_COMMANDS
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 'f' || c == 'F') {
      Serial.println("[測試] 模擬一次跌倒");
      testFallRequest = true;
    }
  }
#endif

  // 求救與跌倒事件要馬上處理
  DeviceEvent event;
  while (xQueueReceive(eventQueue, &event, 0) == pdTRUE) {
    handleEvent(event);
  }

  unsigned long now = millis();
  if (currentFall && now - fallFlagMs >= FALL_ALERT_REARM_MS) currentFall = false;

#if ENABLE_WIFI && ENABLE_FIREBASE
  // 每做完一個網路請求就回到開頭，先看有沒有求救或跌倒。
  // 間隔從做完時算起，網路很慢時下面的工作才輪得到
#if ENABLE_LIVE_MOTION
  if (wifiIsConnected() && now - lastMotionMs >= motionWaitMs) {
    motionWaitMs = handleLiveMotion() ? LIVE_MOTION_INTERVAL_MS : NET_RETRY_INTERVAL_MS;
    lastMotionMs = millis();
    return;
  }
#endif
  if (wifiIsConnected() && now - lastControlMs >= controlWaitMs) {
    bool changed = false;
    controlWaitMs = handleAiSwitch(changed) ? CONTROL_FETCH_INTERVAL_MS : NET_RETRY_INTERVAL_MS;
    lastControlMs = millis();
    if (changed) lastSyncMs = lastControlMs - FIREBASE_SYNC_INTERVAL_MS;  // 馬上回報，網頁才知道切好了
    return;
  }
#endif

  if (now - lastTickMs < LOOP_INTERVAL_MS) {
    delay(5);
    return;
  }
  lastTickMs = now;

  networkLoop();

  if (now - lastGpsMs >= GPS_UPDATE_INTERVAL_MS) {
    lastGpsMs = now;
    lockSensors();
    currentGps = gpsGetData();
    unlockSensors();
  }

  if (now - lastHealthMs >= HEALTH_UPDATE_INTERVAL_MS) {
    lastHealthMs = now;
    handleHealthMonitor();
  }

#if ENABLE_GPS
  if (firstGeofenceFetch || now - lastGeofenceFetchMs >= GEOFENCE_FETCH_INTERVAL_MS) {
    firstGeofenceFetch = false;
    lastGeofenceFetchMs = now;
    handleGeofenceSync();
  }
  handleGeofenceCheck();
#else
  (void)firstGeofenceFetch;
  (void)lastGeofenceFetchMs;
#endif

  if (now - lastSyncMs >= FIREBASE_SYNC_INTERVAL_MS) {
    lastSyncMs = now;
    lockSensors();
    uint32_t steps = fallGetStepCount();
    bool aiEnabled = fallIsAiEnabled();
    unlockSensors();
    reportNet("同步資料", firebaseSyncData(currentGps, currentHealth, steps, currentFall,
                                           aiEnabled, getEpochMs()));
  }

#if DEBUG_PRINT_SENSORS
  if (now - lastPrintMs >= SENSOR_PRINT_INTERVAL_MS) {
    lastPrintMs = now;
    printSensorData();
  }
#else
  (void)lastPrintMs;
#endif
}

// =====================================================================
// 感測器任務：固定 50 Hz（和 AI 模型訓練的取樣率相同）
// =====================================================================

void sensorTask(void *param) {
  const TickType_t period = pdMS_TO_TICKS(IMU_SAMPLE_INTERVAL_MS);
  TickType_t lastWake = xTaskGetTickCount();
  FallResult pendingFall = {false, false, false, 0.0f, -1.0f};
  unsigned long ignoreStartMs = 0, ignoreForMs = 0;  // ignoreForMs = 0 表示沒有在忽略

  for (;;) {
    FallResult result = {false, false, false, 0.0f, -1.0f};

    lockSensors();
    gpsUpdate();
    if (healthReady) healthMonitorUpdate();
    if (imuReady) result = fallDetect();
    unlockSensors();

    if (testFallRequest) {  // 序列埠測試指令：當成偵測到一次跌倒
      testFallRequest = false;
      result.fallDetected = true;
      result.impactMagnitude = 3.0f;
      result.aiConfidence = -1.0f;
    }

    unsigned long now = millis();
    if (ignoreForMs > 0 && now - ignoreStartMs >= ignoreForMs) ignoreForMs = 0;
    if (result.fallDetected && alarmIsIdle() && ignoreForMs == 0) {
      pendingFall = result;
      alarmStartFallCountdown();
    }

    AlarmEvent ev = alarmUpdate();
    if (ev != ALARM_EVT_NONE) {
      if (ev == ALARM_EVT_FALL_CONFIRMED || ev == ALARM_EVT_FALL_CANCELLED) {
        ignoreStartMs = now;
        ignoreForMs = (ev == ALARM_EVT_FALL_CONFIRMED) ? FALL_ALERT_REARM_MS : FALL_CANCEL_GRACE_MS;
      }
      DeviceEvent event = {ev, pendingFall.aiConfidence, pendingFall.impactMagnitude};
      xQueueSend(eventQueue, &event, 0);  // queue 滿就丟掉（loop 還沒處理完上一個）
    }

    vTaskDelayUntil(&lastWake, period);
  }
}

// =====================================================================
// 事件處理（在 loop() 執行，可以花時間做網路請求）
// =====================================================================

void handleEvent(const DeviceEvent &event) {
  Serial.printf("[事件] %s\n", alarmEventToString(event.type));

  switch (event.type) {
    case ALARM_EVT_SOS: {
      lockSensors();
      currentGps = gpsGetData();
      unlockSensors();
      reportNet("LINE 求救通知", lineSendSosAlert(currentGps, getTimestamp()));
      reportNet("上傳求救事件", firebaseSendSosEvent(currentGps, getEpochMs()));
      break;
    }

    case ALARM_EVT_FALL_CONFIRMED: {
      currentFall = true;
      fallFlagMs = millis();
      lockSensors();
      currentGps = gpsGetData();
      unlockSensors();
      Serial.printf("  衝擊 %.2f g，AI 信心度 %s\n", event.impactG,
                    event.aiConfidence >= 0 ? String(event.aiConfidence, 2).c_str() : "未使用");
      reportNet("LINE 跌倒通知",
                lineSendFallAlert(currentGps, getTimestamp(), event.aiConfidence, event.impactG));
      reportNet("上傳跌倒事件",
                firebaseSendFallEvent(currentGps, event.aiConfidence, event.impactG,
                                      getEpochMs()));
      break;
    }

    case ALARM_EVT_FALL_CANCELLED:
      Serial.println("  長者按下取消，不發送通知");
      break;

    default:
      break;
  }
}

void handleHealthMonitor() {
  lockSensors();
  currentHealth = healthMonitorRead();
  unlockSensors();
  if (!currentHealth.isValid || !currentHealth.isAbnormal) return;

  String timestamp = getTimestamp();
  if (healthIsHeartRateAbnormal(currentHealth)) {
    String msg = String(currentHealth.heartRate < HEART_RATE_MIN ? "心率過低：" : "心率過高：") +
                 currentHealth.heartRate + " bpm（正常 " + HEART_RATE_MIN + "–" +
                 HEART_RATE_MAX + " bpm）";
    reportNet("LINE 心率警報",
              lineSendHealthAlert(LINE_ALERT_HEART_RATE, msg, currentGps, timestamp));
  }
  if (healthIsSpO2Low(currentHealth)) {
    String msg = String("血氧過低：") + currentHealth.spO2 + "%（警戒值 " +
                 SPO2_ALERT_THRESHOLD + "%）";
    reportNet("LINE 血氧警報", lineSendHealthAlert(LINE_ALERT_SPO2, msg, currentGps, timestamp));
  }
}

// 上傳上次之後的加速度；失敗的話留到下次一起送
bool handleLiveMotion() {
  static MotionSample samples[LIVE_MOTION_BUFFER];
  static uint32_t sentSeq = 0;

  uint32_t nextSeq = sentSeq;
  lockSensors();
  uint16_t count = fallCopyMotion(nextSeq, samples);
  unlockSensors();

  unsigned long startMs = millis();
  NetResult result = firebaseSendMotion(samples, count, nextSeq - count, getEpochMs());
  reportNet("上傳即時加速度", result);
  if (result != NET_OK) return false;
  sentSeq = nextSeq;
#if DEBUG_PRINT_SENSORS
  Serial.printf("[即時] 上傳 %u 筆加速度，花 %lu ms，剩餘記憶體 %u KB（最低 %u KB）\n", count,
                millis() - startMs, ESP.getFreeHeap() / 1024, ESP.getMinFreeHeap() / 1024);
#else
  (void)startMs;
#endif
  return true;
}

// 套用網頁上的 AI 開關
bool handleAiSwitch(bool &changed) {
  static bool lastWanted = true;  // 開機預設開啟
  bool wanted = true;
  NetResult result = firebaseFetchAiSwitch(wanted);
  reportNet("讀取 AI 開關", result);
  if (result != NET_OK) return false;

  changed = (wanted != lastWanted);
  if (changed) {
    lockSensors();
    fallSetAiEnabled(wanted);
    unlockSensors();
    lastWanted = wanted;
    Serial.printf("[AI] 網頁切換：%s\n", wanted ? "開啟" : "關閉，只用閾值判斷");
  }
  return true;
}

// 下載 App 設定的圍欄，有變動才套用
void handleGeofenceSync() {
  static GeofenceZone lastZones[GEOFENCE_MAX_ZONES];
  static int lastCount = -1;

  GeofenceZone zones[GEOFENCE_MAX_ZONES];
  int count = firebaseFetchGeofences(zones, GEOFENCE_MAX_ZONES);
  if (count < 0) return;  // 下載失敗或沒開 Firebase：繼續用目前的圍欄

  bool changed = (count != lastCount);
  for (int i = 0; !changed && i < count; i++) {
    changed = zones[i].lat != lastZones[i].lat || zones[i].lng != lastZones[i].lng ||
              zones[i].radiusM != lastZones[i].radiusM;
  }
  if (!changed) return;

  Serial.println("[圍欄] 套用 App 的圍欄設定");
  geofenceSetZones(zones, count);
  for (int i = 0; i < count; i++) lastZones[i] = zones[i];
  lastCount = count;
  geofenceChanged = true;
}

// 只在「圍欄內 → 圍欄外」的那一刻通知
void handleGeofenceCheck() {
  static GeofenceStatus prevStatus = GEO_GPS_INVALID;
  if (!currentGps.isValid) return;  // 沒定位時保留上一次的狀態

  if (geofenceChanged) {  // 圍欄剛換過，不拿舊圍欄的狀態來比
    prevStatus = GEO_GPS_INVALID;
    geofenceChanged = false;
  }

  GeofenceStatus status = geofenceCheck(currentGps);
  if (status == GEO_OUTSIDE && prevStatus == GEO_INSIDE) {
    Serial.printf("[圍欄] 離開安全範圍，距中心 %.0f 公尺\n",
                  geofenceGetDistanceFromCenter(currentGps));
    reportNet("LINE 圍欄警報", lineSendGeofenceAlert(currentGps, getTimestamp()));
  }
  prevStatus = status;
}

// =====================================================================
// 小工具
// =====================================================================

void printSensorData() {
  ImuData imu;
  lockSensors();
  bool hasImu = fallGetLastImu(imu);
  uint32_t steps = fallGetStepCount();
  unlockSensors();

  if (hasImu) {
    float mag = sqrtf(imu.ax * imu.ax + imu.ay * imu.ay + imu.az * imu.az);
    Serial.printf("[感測] 加速度 x=%5.2f y=%5.2f z=%5.2f g（合成 %.2f g）| "
                  "角速度 x=%6.1f y=%6.1f z=%6.1f °/s | 步數 %lu\n",
                  imu.ax, imu.ay, imu.az, mag, imu.gx, imu.gy, imu.gz, (unsigned long)steps);
  } else if (!imuReady) {
    Serial.println("[感測] 沒有 MPU6050 資料");
  }
#if ENABLE_HEALTH
  if (currentHealth.isValid) {
    Serial.printf("[感測] 心率 %d bpm | 血氧 %d%%\n", currentHealth.heartRate, currentHealth.spO2);
  }
#endif
#if ENABLE_GPS
  if (currentGps.isValid) {
    Serial.printf("[感測] GPS %.6f, %.6f | 衛星 %d\n", currentGps.latitude,
                  currentGps.longitude, currentGps.satellites);
  }
#endif
}

void reportNet(const char *what, NetResult result) {
  if (result == NET_OK || result == NET_DISABLED || result == NET_THROTTLED) return;
  Serial.printf("[網路] %s失敗：%s\n", what, netResultToString(result));
}

// Unix 毫秒：先用網路校時，沒有再用 GPS，都沒有回傳 0
uint64_t getEpochMs() {
  uint64_t ms = timeGetEpochMs();
  if (ms > 0) return ms;
  lockSensors();
  ms = gpsGetEpochMs();
  unlockSensors();
  return ms;
}

// 給 LINE 訊息用的時間字串（UTC+8）
String getTimestamp() {
  String t = timeGetFormatted();
  if (t.length() > 0) return t;
  lockSensors();
  t = gpsGetTimestamp();
  unlockSensors();
  if (t.length() > 0) return t;
  return "開機後 " + String(millis() / 1000UL) + " 秒（時間未校正）";
}
