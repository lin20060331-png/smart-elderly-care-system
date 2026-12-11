/*
 * firebase_sync.cpp - Firebase 資料同步模組實作
 * 使用 Firebase ESP32 Client 函式庫上傳 JSON 資料
 * 至 Firebase Realtime Database
 */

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

bool firebaseInit() {
  if (!WiFi.isConnected()) {
    Serial.println("[Firebase] WiFi 未連線，無法初始化");
    return false;
  }

  // 設定 Firebase 主機與認證金鑰
  firebaseConfig.host = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token = FIREBASE_AUTH;

  // 設定資料緩衝區大小
  firebaseData.setBSSLBufferSize(1024, 1024);

  // 初始化 Firebase
  Firebase.begin(&firebaseConfig, &firebaseAuth);
  Firebase.reconnectWiFi(true);

  // 設定讀寫超時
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
  const String &timestamp
) {
  if (!firebaseReady) {
    Serial.println("[Firebase] 未初始化");
    return FB_CONNECT_FAILED;
  }

  if (!WiFi.isConnected()) {
    Serial.println("[Firebase] WiFi 未連線，跳過同步");
    return FB_CONNECT_FAILED;
  }

  // 使用 ArduinoJson 建立 JSON 資料
  // 格式符合規格定義的標準 JSON 結構
  StaticJsonDocument<512> doc;
  doc["userId"]       = USER_ID;
  doc["timestamp"]    = timestamp;
  doc["latitude"]     = gps.isValid ? gps.latitude : 0.0;
  doc["longitude"]    = gps.isValid ? gps.longitude : 0.0;
  doc["heartRate"]    = health.isValid ? health.heartRate : 0;
  doc["oxygen"]       = health.isValid ? health.spO2 : 0;
  doc["steps"]        = steps;
  doc["fallDetected"] = fallDetected;

  // 序列化 JSON
  String jsonStr;
  serializeJson(doc, jsonStr);

  Serial.printf("[Firebase] 上傳資料：%s\n", jsonStr.c_str());

  // 上傳至 Firebase（覆蓋 latest 節點）
  FirebaseJson fireJson;
  fireJson.setJsonData(jsonStr);

  String latestPath = String(FIREBASE_PATH) + "/latest";
  if (!Firebase.set(firebaseData, latestPath, fireJson)) {
    Serial.printf("[Firebase] 上傳失敗：%s\n", firebaseData.errorReason().c_str());
    return FB_SEND_FAILED;
  }

  // 同時寫入歷史紀錄（以時間戳為 key）
  String historyPath = String(FIREBASE_PATH) + "/history/" + timestamp;
  // 替換路徑中不允許的字元
  historyPath.replace(" ", "_");
  historyPath.replace(":", "-");

  if (!Firebase.set(firebaseData, historyPath, fireJson)) {
    Serial.printf("[Firebase] 歷史紀錄寫入失敗：%s\n",
                  firebaseData.errorReason().c_str());
    // 歷史寫入失敗不回傳錯誤，latest 已成功
  }

  Serial.println("[Firebase] 資料同步成功");
  return FB_OK;
}

FirebaseStatus firebaseSendAlert(
  const String &alertType,
  const String &message,
  const GpsData &gps,
  const String &timestamp
) {
  if (!firebaseReady || !WiFi.isConnected()) {
    return FB_CONNECT_FAILED;
  }

  // 建立警報 JSON
  StaticJsonDocument<512> doc;
  doc["userId"]    = USER_ID;
  doc["timestamp"] = timestamp;
  doc["alertType"] = alertType;
  doc["message"]   = message;
  doc["latitude"]  = gps.isValid ? gps.latitude : 0.0;
  doc["longitude"] = gps.isValid ? gps.longitude : 0.0;
  doc["resolved"]  = false;

  String jsonStr;
  serializeJson(doc, jsonStr);

  // 使用 push 新增（每次產生新的唯一 key）
  FirebaseJson fireJson;
  fireJson.setJsonData(jsonStr);

  String alertPath = String(FIREBASE_PATH) + "/alerts";
  if (!Firebase.push(firebaseData, alertPath, fireJson)) {
    Serial.printf("[Firebase] 警報上傳失敗：%s\n",
                  firebaseData.errorReason().c_str());
    return FB_SEND_FAILED;
  }

  Serial.printf("[Firebase] 警報已上傳：%s\n", alertType.c_str());
  return FB_OK;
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
