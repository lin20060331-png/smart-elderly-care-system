/*
 * firebase_sync.cpp - Firebase 資料同步模組實作
 * 使用 Firebase ESP32 Client 函式庫上傳 JSON 資料
 * 至 Firebase Realtime Database（以資料庫密鑰認證）
 *
 * 裝置寫入 latest、healthData、location、fallEvents、device，讀取 geofences；
 * 警報（/alerts）由 Cloud Functions 產生，裝置不寫。
 */

// 讓 ArduinoJson 支援 64 位元整數（timestamp 為 Unix 毫秒，超過 32 位元）
#define ARDUINOJSON_USE_LONG_LONG 1

#include "firebase_sync.h"
#include "config.h"
#include <WiFi.h>
#include <FirebaseESP32.h>
#include <ArduinoJson.h>

// Firebase 物件
static FirebaseData firebaseData;
static FirebaseAuth firebaseAuth;
static FirebaseConfig firebaseConfig;
static bool firebaseReady = false;

// 內部函式

// 將 ArduinoJson 文件寫入指定路徑（set 覆蓋 或 push 新增）
static bool writeJson(const String &path, JsonDocument &doc, bool usePush) {
  String jsonStr;
  serializeJson(doc, jsonStr);

  FirebaseJson fireJson;
  fireJson.setJsonData(jsonStr);

  bool ok = usePush ? Firebase.push(firebaseData, path, fireJson)
                    : Firebase.set(firebaseData, path, fireJson);
  if (!ok) {
    Serial.printf("[Firebase] 寫入 %s 失敗：%s\n",
                  path.c_str(), firebaseData.errorReason().c_str());
  }
  return ok;
}

// 時間已同步時才加入 timestamp 欄位（Unix 毫秒）
static void addTimestamp(JsonDocument &doc, uint64_t timestampMs) {
  if (timestampMs > 0) {
    doc["timestamp"] = timestampMs;
  }
}

// 公開函式

bool firebaseInit() {
  if (!WiFi.isConnected()) {
    Serial.println("[Firebase] WiFi 未連線，無法初始化");
    return false;
  }

  // 設定 Firebase 主機與認證金鑰（資料庫密鑰，不受 RTDB 安全規則限制）
  firebaseConfig.host = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token = FIREBASE_AUTH;

  // 設定資料緩衝區大小
  firebaseData.setBSSLBufferSize(1024, 1024);

  // 初始化 Firebase
  Firebase.begin(&firebaseConfig, &firebaseAuth);
  Firebase.reconnectWiFi(false); // WiFi 重連交給 wifi_manager，避免兩邊同時重連

  // 設定回應大小
  firebaseData.setResponseSize(1024);

  firebaseReady = true;
  Serial.println("[Firebase] 初始化成功");
  return true;
}

FirebaseStatus firebaseSyncData(
  const GpsData &gps,
  const HealthData &health,
  uint32_t steps,
  bool fallDetected,
  uint64_t timestampMs
) {
  if (!firebaseReady) {
    Serial.println("[Firebase] 未初始化");
    return FB_CONNECT_FAILED;
  }

  if (!WiFi.isConnected()) {
    Serial.println("[Firebase] WiFi 未連線，跳過同步");
    return FB_CONNECT_FAILED;
  }

  const String basePath = String(FIREBASE_PATH);

  // 1. /users/{elderId}/latest（set）
  {
    StaticJsonDocument<384> doc;
    addTimestamp(doc, timestampMs);
    doc["heartRate"]    = health.heartRate;   // 無量測時為 0
    doc["spO2"]         = health.spO2;        // 無量測時為 0
    doc["steps"]        = steps;
    doc["latitude"]     = gps.latitude;       // GPS 無效時為最後已知座標（或 0）
    doc["longitude"]    = gps.longitude;
    doc["gpsValid"]     = gps.isValid;
    doc["healthValid"]  = health.isValid;
    doc["fallDetected"] = fallDetected;

    if (!writeJson(basePath + "/latest", doc, false)) {
      return FB_SEND_FAILED;
    }
  }

  // 2. /users/{elderId}/healthData（push，僅在量測有效時）
  if (health.isValid) {
    StaticJsonDocument<192> doc;
    addTimestamp(doc, timestampMs);
    doc["heartRate"] = health.heartRate;
    doc["spO2"]      = health.spO2;
    doc["steps"]     = steps;
    writeJson(basePath + "/healthData", doc, true);
  }

  // 3. /users/{elderId}/location（set，僅在 GPS 定位有效時）
  if (gps.isValid) {
    StaticJsonDocument<256> doc;
    addTimestamp(doc, timestampMs);
    doc["latitude"]   = gps.latitude;
    doc["longitude"]  = gps.longitude;
    doc["speed"]      = gps.speed;        // km/h
    doc["satellites"] = gps.satellites;
    writeJson(basePath + "/location", doc, false);
  }

  Serial.println("[Firebase] 資料同步完成");
  return FB_OK;
}

FirebaseStatus firebaseSendFallEvent(
  const GpsData &gps,
  float confidence,
  uint64_t timestampMs
) {
  if (!firebaseReady || !WiFi.isConnected()) {
    return FB_CONNECT_FAILED;
  }

  StaticJsonDocument<256> doc;
  addTimestamp(doc, timestampMs);
  doc["latitude"]   = gps.latitude;
  doc["longitude"]  = gps.longitude;
  doc["gpsValid"]   = gps.isValid;
  doc["confidence"] = confidence;

  // 使用 push 新增（每次產生新的唯一 key）
  if (!writeJson(String(FIREBASE_PATH) + "/fallEvents", doc, true)) {
    return FB_SEND_FAILED;
  }

  Serial.println("[Firebase] 跌倒事件已上傳");
  return FB_OK;
}

FirebaseStatus firebaseRegisterDevice() {
  if (!firebaseReady || !WiFi.isConnected()) {
    return FB_CONNECT_FAILED;
  }

  StaticJsonDocument<192> doc;
  doc["pairingCode"] = PAIRING_CODE;
  doc["firmware"]    = FIRMWARE_VERSION;

  if (!writeJson(String(FIREBASE_PATH) + "/device", doc, false)) {
    return FB_SEND_FAILED;
  }
  Serial.println("[Firebase] 裝置資訊已登記");
  return FB_OK;
}

int firebaseFetchGeofences(GeofenceZone *zones, int maxZones) {
  if (!firebaseReady || !WiFi.isConnected()) {
    return -1;
  }

  String path = String(FIREBASE_PATH) + "/geofences";
  if (!Firebase.get(firebaseData, path)) {
    Serial.printf("[Firebase] 讀取圍欄失敗：%s\n", firebaseData.errorReason().c_str());
    return -1;
  }

  // 節點不存在 = App 沒有啟用中的圍欄
  if (firebaseData.dataType() != "json") {
    return 0;
  }

  // 格式：{ "<圍欄文件ID>": { "lat": 25.03, "lng": 121.56, "radius": 500 }, ... }
  StaticJsonDocument<1024> doc;
  DeserializationError err = deserializeJson(doc, firebaseData.jsonString());
  if (err) {
    Serial.printf("[Firebase] 圍欄資料解析失敗：%s\n", err.c_str());
    return -1;
  }

  int count = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    if (count >= maxZones) break;
    JsonObject z = kv.value().as<JsonObject>();
    double lat = z["lat"] | 0.0;
    double lng = z["lng"] | 0.0;
    double radius = z["radius"] | 0.0;
    if (radius <= 0.0 || lat < -90.0 || lat > 90.0 || lng < -180.0 || lng > 180.0) continue;
    zones[count].lat = lat;
    zones[count].lng = lng;
    zones[count].radiusM = radius;
    count++;
  }
  return count;
}

String firebaseStatusToString(FirebaseStatus status) {
  switch (status) {
    case FB_OK:             return "成功";
    case FB_CONNECT_FAILED: return "連線失敗";
    case FB_AUTH_FAILED:    return "認證失敗";
    case FB_SEND_FAILED:    return "傳送失敗";
    case FB_TIMEOUT:        return "逾時";
    default:                return "未知錯誤";
  }
}
