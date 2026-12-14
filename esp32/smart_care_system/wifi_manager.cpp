/*
 * wifi_manager.cpp - WiFi 連線管理模組實作
 * 提供非阻塞式自動重連機制
 * 包含 NTP 時間同步功能
 */

#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>

// 上次嘗試重連的時間（用於非阻塞式重連）
static unsigned long lastReconnectAttemptMs = 0;

// WiFi 事件回呼（用於除錯）
static void onWiFiEvent(WiFiEvent_t event) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      Serial.println("[WiFi] 已連接到 AP");
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      Serial.print("[WiFi] 取得 IP：");
      Serial.println(WiFi.localIP());
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      Serial.println("[WiFi] 連線中斷");
      break;
    default:
      break;
  }
}

bool wifiInit() {
  Serial.println("[WiFi] 正在連線...");
  Serial.printf("[WiFi] SSID: %s\n", WIFI_SSID);

  // 註冊事件回呼
  WiFi.onEvent(onWiFiEvent);

  // 設定為 Station 模式（連接到路由器）
  WiFi.mode(WIFI_STA);

  // 設定自動重連（ESP-IDF 層級）
  WiFi.setAutoReconnect(true);

  // 開始連線
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // 阻塞等待連線（僅在初始化時）
  unsigned long startMs = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - startMs > WIFI_CONNECT_TIMEOUT_MS) {
      Serial.println("[WiFi] 連線逾時");
      return false;
    }
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.printf("[WiFi] 連線成功，IP: %s\n", WiFi.localIP().toString().c_str());
  Serial.printf("[WiFi] 訊號強度(RSSI): %d dBm\n", WiFi.RSSI());

  return true;
}

bool wifiIsConnected() {
  return (WiFi.status() == WL_CONNECTED);
}

bool wifiReconnect() {
  unsigned long now = millis();

  // 非阻塞式：限制重連頻率
  if (now - lastReconnectAttemptMs < WIFI_RECONNECT_INTERVAL_MS) {
    return false;
  }
  lastReconnectAttemptMs = now;

  Serial.println("[WiFi] 嘗試重新連線...");

  // 斷開現有連線並重新開始連線（不等待結果，避免阻塞 IMU / 心率取樣）
  // 連線結果由下一次 wifiIsConnected() 判斷；連上後主程式會重新啟動 NTP 同步
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  return (WiFi.status() == WL_CONNECTED);
}

void wifiEnsureConnection() {
  if (!wifiIsConnected()) {
    wifiReconnect();
  }
}

String wifiGetIP() {
  if (wifiIsConnected()) {
    return WiFi.localIP().toString();
  }
  return "未連線";
}

void wifiInitTime() {
  // 啟動 NTP 背景同步（UTC+8 台灣時區），非阻塞：
  // SNTP 會在背景完成同步，之後以 wifiIsTimeSynced() 判斷
  configTime(NTP_GMT_OFFSET_SEC, NTP_DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  Serial.println("[WiFi] 已啟動 NTP 時間同步（背景進行）");
}

bool wifiIsTimeSynced() {
  // 未同步前系統時間從 1970 年起算，遠小於門檻值
  return (time(nullptr) > (time_t)NTP_VALID_EPOCH_SEC);
}

uint64_t wifiGetEpochMs() {
  if (!wifiIsTimeSynced()) {
    return 0; // 尚未同步
  }
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)(tv.tv_usec / 1000);
}

String wifiGetFormattedTime() {
  if (!wifiIsTimeSynced()) {
    return "時間未同步";
  }

  // 第二個參數 0：不等待（預設會阻塞最多 5 秒）
  struct tm timeInfo;
  if (!getLocalTime(&timeInfo, 0)) {
    return "時間未同步";
  }

  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeInfo);
  return String(buf);
}
