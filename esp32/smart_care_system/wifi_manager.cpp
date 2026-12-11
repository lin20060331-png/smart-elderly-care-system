/*
 * wifi_manager.cpp - WiFi 連線管理模組實作
 * 提供非阻塞式自動重連機制
 * 包含 NTP 時間同步功能
 */

#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>
#include <time.h>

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

  // 斷開現有連線
  WiFi.disconnect();
  delay(100);

  // 重新連線
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // 短暫等待（非完全阻塞，最多等 3 秒）
  unsigned long waitStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - waitStart < 3000) {
    delay(100);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WiFi] 重連成功");
    return true;
  }

  Serial.println("[WiFi] 重連失敗，稍後再試");
  return false;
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
  // 使用 NTP 同步系統時間（UTC+8 台灣時區）
  configTime(NTP_GMT_OFFSET_SEC, NTP_DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  Serial.println("[WiFi] NTP 時間同步中...");

  // 等待時間同步（最多 10 秒）
  struct tm timeInfo;
  int retries = 0;
  while (!getLocalTime(&timeInfo) && retries < 10) {
    delay(1000);
    retries++;
  }

  if (retries < 10) {
    Serial.println("[WiFi] NTP 時間同步成功");
    Serial.printf("[WiFi] 目前時間：%s\n", wifiGetFormattedTime().c_str());
  } else {
    Serial.println("[WiFi] NTP 時間同步失敗");
  }
}

String wifiGetFormattedTime() {
  struct tm timeInfo;
  if (!getLocalTime(&timeInfo)) {
    return "時間未同步";
  }

  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeInfo);
  return String(buf);
}
