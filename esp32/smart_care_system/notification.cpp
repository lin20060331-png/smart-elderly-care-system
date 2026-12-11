/*
 * notification.cpp - LINE Notify 通知模組實作
 * 透過 HTTPS POST 呼叫 LINE Notify API
 * 發送跌倒、健康異常、圍欄越界等緊急警報
 */

#include "notification.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>

// 上次發送通知的時間（用於速率限制）
static unsigned long lastNotifyTimeMs = 0;
#define NOTIFY_MIN_INTERVAL_MS 5000 // 最短通知間隔（避免連續轟炸）

void notificationInit() {
  lastNotifyTimeMs = 0;
  Serial.println("[通知] LINE Notify 模組初始化完成");
}

// ==================== 內部：發送 LINE Notify ====================
static NotifyResult sendLineNotify(const String &message) {
  // 速率限制檢查
  unsigned long now = millis();
  if (now - lastNotifyTimeMs < NOTIFY_MIN_INTERVAL_MS && lastNotifyTimeMs > 0) {
    Serial.println("[通知] 發送頻率過高，跳過此次通知");
    return NOTIFY_RATE_LIMITED;
  }

  if (!WiFi.isConnected()) {
    Serial.println("[通知] WiFi 未連線，無法發送通知");
    return NOTIFY_CONNECT_FAILED;
  }

  // 建立 HTTPS 安全連線
  WiFiClientSecure client;
  client.setInsecure(); // 跳過憑證驗證（正式環境建議使用 CA 憑證）

  if (!client.connect(LINE_NOTIFY_HOST, 443)) {
    Serial.println("[通知] 無法連線到 LINE Notify 伺服器");
    return NOTIFY_CONNECT_FAILED;
  }

  // 組合 POST 請求
  String body = "message=" + message;

  String request =
    String("POST ") + LINE_NOTIFY_PATH + " HTTP/1.1\r\n" +
    "Host: " + LINE_NOTIFY_HOST + "\r\n" +
    "Authorization: Bearer " + LINE_NOTIFY_TOKEN + "\r\n" +
    "Content-Type: application/x-www-form-urlencoded\r\n" +
    "Content-Length: " + String(body.length()) + "\r\n" +
    "Connection: close\r\n\r\n" +
    body;

  // 發送請求
  client.print(request);

  // 等待回應（最多 5 秒）
  unsigned long waitStart = millis();
  while (!client.available() && millis() - waitStart < 5000) {
    delay(50);
  }

  // 讀取回應狀態碼
  NotifyResult result = NOTIFY_SEND_FAILED;
  if (client.available()) {
    String responseLine = client.readStringUntil('\n');

    if (responseLine.indexOf("200") > 0) {
      result = NOTIFY_OK;
      Serial.println("[通知] LINE 通知發送成功");
    } else if (responseLine.indexOf("401") > 0) {
      result = NOTIFY_AUTH_FAILED;
      Serial.println("[通知] LINE 認證失敗，請檢查 Token");
    } else if (responseLine.indexOf("429") > 0) {
      result = NOTIFY_RATE_LIMITED;
      Serial.println("[通知] LINE API 速率限制");
    } else {
      Serial.printf("[通知] LINE API 回應：%s\n", responseLine.c_str());
    }
  } else {
    Serial.println("[通知] LINE API 無回應");
  }

  client.stop();
  lastNotifyTimeMs = millis();
  return result;
}

// ==================== 公開函式 ====================

NotifyResult notifySendFallAlert(const GpsData &gps, const String &timestamp) {
  String msg = "\n";
  msg += "🚨 【跌倒警報】\n";
  msg += "使用者 " + String(USER_ID) + " 偵測到跌倒！\n";
  msg += "時間：" + timestamp + "\n";

  if (gps.isValid) {
    msg += "位置：" + String(gps.latitude, 6) + ", " + String(gps.longitude, 6) + "\n";
    msg += "Google Maps：https://maps.google.com/?q=" +
           String(gps.latitude, 6) + "," + String(gps.longitude, 6) + "\n";
  } else {
    msg += "位置：GPS 訊號不可用\n";
  }

  msg += "請立即確認安全狀況！";
  return sendLineNotify(msg);
}

NotifyResult notifySendHealthAlert(
  const String &message,
  const GpsData &gps,
  const String &timestamp
) {
  String msg = "\n";
  msg += "🏥 【健康異常警報】\n";
  msg += "使用者 " + String(USER_ID) + "\n";
  msg += "時間：" + timestamp + "\n";
  msg += message;

  if (gps.isValid) {
    msg += "位置：" + String(gps.latitude, 6) + ", " + String(gps.longitude, 6) + "\n";
  }

  msg += "請關注使用者健康狀況！";
  return sendLineNotify(msg);
}

NotifyResult notifySendGeofenceAlert(const GpsData &gps, const String &timestamp) {
  String msg = "\n";
  msg += "📍 【圍欄越界警報】\n";
  msg += "使用者 " + String(USER_ID) + " 已離開安全範圍！\n";
  msg += "時間：" + timestamp + "\n";

  if (gps.isValid) {
    msg += "目前位置：" + String(gps.latitude, 6) + ", " + String(gps.longitude, 6) + "\n";
    msg += "Google Maps：https://maps.google.com/?q=" +
           String(gps.latitude, 6) + "," + String(gps.longitude, 6) + "\n";
  }

  msg += "請確認使用者是否安全！";
  return sendLineNotify(msg);
}

NotifyResult notifySendMessage(const String &message) {
  return sendLineNotify("\n" + message);
}

String notifyResultToString(NotifyResult result) {
  switch (result) {
    case NOTIFY_OK:             return "發送成功";
    case NOTIFY_CONNECT_FAILED: return "連線失敗";
    case NOTIFY_SEND_FAILED:    return "發送失敗";
    case NOTIFY_RATE_LIMITED:   return "速率限制";
    case NOTIFY_AUTH_FAILED:    return "認證失敗";
    default:                    return "未知錯誤";
  }
}
