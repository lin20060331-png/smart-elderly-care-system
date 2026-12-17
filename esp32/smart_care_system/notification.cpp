/*
 * notification.cpp - LINE Messaging API 通知模組實作
 * 透過 HTTPS POST 呼叫 LINE Messaging API 的 push 訊息端點
 *   POST https://api.line.me/v2/bot/message/push
 *   Authorization: Bearer <LINE_CHANNEL_ACCESS_TOKEN>
 *   {"to": LINE_TARGET_ID, "messages": [{"type": "text", "text": "..."}]}
 * 發送跌倒、健康異常、圍欄越界等緊急警報
 *
 * 節流機制：健康、圍欄警報同類型每 ALERT_THROTTLE_MS（5 分鐘）最多成功發送一次；
 * 發送失敗時，同類型至少間隔 NOTIFY_RETRY_INTERVAL_MS 才重試，避免連續阻塞。
 * 跌倒警報例外：一律立即發送，不受節流限制。
 */

#include "notification.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

#define NOTIFY_RETRY_INTERVAL_MS 30000UL // 發送失敗後同類型重試的最短間隔

// api.line.me 的根憑證：DigiCert Global Root G3（有效期限至 2038-01-15）
static const char LINE_ROOT_CA[] PROGMEM =
"-----BEGIN CERTIFICATE-----\n"
"MIICPzCCAcWgAwIBAgIQBVVWvPJepDU1w6QP1atFcjAKBggqhkjOPQQDAzBhMQswCQYDVQQGEwJV\n"
"UzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3d3cuZGlnaWNlcnQuY29tMSAwHgYD\n"
"VQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBHMzAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAw\n"
"MDBaMGExCzAJBgNVBAYTAlVTMRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5k\n"
"aWdpY2VydC5jb20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEczMHYwEAYHKoZIzj0C\n"
"AQYFK4EEACIDYgAE3afZu4q4C/sLfyHS8L6+c/MzXRq8NOrexpu80JX28MzQC7phW1FGfp4tn+6O\n"
"YwwX7Adw9c+ELkCDnOg/QW07rdOkFFk2eJ0DQ+4QE2xy3q6Ip6FrtUPOZ9wj/wMco+I+o0IwQDAP\n"
"BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUs9tIpPmhxdiuNkHMEWNp\n"
"Yim8S8YwCgYIKoZIzj0EAwMDaAAwZQIxAK288mw/EkrRLTnDCgmXc/SINoyIJ7vmiI1Qhadj+Z4y\n"
"3maTD/HMsQmP3Wyr+mt/oAIwOWZbwmSNuJ5Q3KjVSaLtx9zRSX8XAbjIho9OjIgrqJqpisXRAL34\n"
"VOKa5Vt8sycX\n"
"-----END CERTIFICATE-----\n";

// 各類型警報的節流狀態
static bool hasSent[NOTIFY_ALERT_TYPE_COUNT];
static unsigned long lastSentMs[NOTIFY_ALERT_TYPE_COUNT];
static bool hasAttempted[NOTIFY_ALERT_TYPE_COUNT];
static unsigned long lastAttemptMs[NOTIFY_ALERT_TYPE_COUNT];

void notificationInit() {
  for (int i = 0; i < NOTIFY_ALERT_TYPE_COUNT; i++) {
    hasSent[i] = false;
    lastSentMs[i] = 0;
    hasAttempted[i] = false;
    lastAttemptMs[i] = 0;
  }

  if (strcmp(LINE_CHANNEL_ACCESS_TOKEN, "YOUR_LINE_CHANNEL_ACCESS_TOKEN") == 0 ||
      strcmp(LINE_TARGET_ID, "YOUR_LINE_USER_OR_GROUP_ID") == 0) {
    Serial.println("[通知] 尚未設定 LINE_CHANNEL_ACCESS_TOKEN / LINE_TARGET_ID，LINE 通知將無法發送");
  }
  Serial.println("[通知] LINE Messaging API 模組初始化完成");
}

// 內部：節流判斷
static bool isThrottled(NotifyAlertType type) {
  unsigned long now = millis();
  if (hasSent[type] && now - lastSentMs[type] < ALERT_THROTTLE_MS) {
    return true;
  }
  if (hasAttempted[type] && now - lastAttemptMs[type] < NOTIFY_RETRY_INTERVAL_MS) {
    return true;
  }
  return false;
}

// 內部：發送 LINE push 訊息
static NotifyResult sendLinePush(const String &text) {
  if (!WiFi.isConnected()) {
    Serial.println("[通知] WiFi 未連線，無法發送 LINE 訊息");
    return NOTIFY_CONNECT_FAILED;
  }

  // 使用 ArduinoJson 組合請求內容（自動處理換行、引號等跳脫字元）
  StaticJsonDocument<2048> doc;
  doc["to"] = LINE_TARGET_ID;
  JsonArray messages = doc.createNestedArray("messages");
  JsonObject textMessage = messages.createNestedObject();
  textMessage["type"] = "text";
  textMessage["text"] = text;

  String body;
  serializeJson(doc, body);

  // 建立 HTTPS 安全連線
  WiFiClientSecure client;
  client.setCACert(LINE_ROOT_CA); // 驗證 LINE 伺服器憑證

  HTTPClient http;
  http.setTimeout(LINE_HTTP_TIMEOUT_MS);
  if (!http.begin(client, LINE_PUSH_URL)) {
    Serial.println("[通知] 無法連線到 LINE Messaging API 伺服器");
    return NOTIFY_CONNECT_FAILED;
  }

  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + LINE_CHANNEL_ACCESS_TOKEN);

  int httpCode = http.POST(body);

  NotifyResult result = NOTIFY_SEND_FAILED;
  if (httpCode == 200) {
    result = NOTIFY_OK;
    Serial.println("[通知] LINE 訊息發送成功");
  } else if (httpCode == 401 || httpCode == 403) {
    result = NOTIFY_AUTH_FAILED;
    Serial.println("[通知] LINE 認證失敗，請檢查 Channel Access Token 與接收者 ID");
  } else if (httpCode == 429) {
    result = NOTIFY_RATE_LIMITED;
    Serial.println("[通知] LINE API 速率限制或已達每月訊息上限");
  } else if (httpCode < 0) {
    result = NOTIFY_CONNECT_FAILED;
    Serial.printf("[通知] LINE API 連線錯誤：%s\n", http.errorToString(httpCode).c_str());
  } else {
    Serial.printf("[通知] LINE API 回應 %d：%s\n", httpCode, http.getString().c_str());
  }

  http.end();
  return result;
}

// 帶節流的警報發送
static NotifyResult sendAlert(NotifyAlertType type, const String &text) {
  if (isThrottled(type)) {
    Serial.println("[通知] 同類型警報 5 分鐘內已發送過，略過此次 LINE 通知");
    return NOTIFY_THROTTLED;
  }

  hasAttempted[type] = true;
  lastAttemptMs[type] = millis();

  NotifyResult result = sendLinePush(text);
  if (result == NOTIFY_OK) {
    hasSent[type] = true;
    lastSentMs[type] = millis();
  }
  return result;
}

// 公開函式

NotifyResult notifySendFallAlert(const GpsData &gps, const String &timestamp) {
  String msg = "🚨 【跌倒警報】\n";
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

  // 跌倒為最高優先警報：不經節流判斷，一律發送
  NotifyResult result = sendLinePush(msg);
  if (result == NOTIFY_OK) {
    hasSent[NOTIFY_ALERT_FALL] = true;
    lastSentMs[NOTIFY_ALERT_FALL] = millis();
  }
  return result;
}

NotifyResult notifySendHealthAlert(
  NotifyAlertType type,
  const String &message,
  const GpsData &gps,
  const String &timestamp
) {
  String msg = "🏥 【健康異常警報】\n";
  msg += "使用者 " + String(USER_ID) + "\n";
  msg += "時間：" + timestamp + "\n";
  msg += message;
  if (!message.endsWith("\n")) msg += "\n";

  if (gps.isValid) {
    msg += "位置：" + String(gps.latitude, 6) + ", " + String(gps.longitude, 6) + "\n";
  }

  msg += "請關注使用者健康狀況！";
  return sendAlert(type, msg);
}

NotifyResult notifySendGeofenceAlert(const GpsData &gps, const String &timestamp) {
  String msg = "📍 【圍欄越界警報】\n";
  msg += "使用者 " + String(USER_ID) + " 已離開安全範圍！\n";
  msg += "時間：" + timestamp + "\n";

  if (gps.isValid) {
    msg += "目前位置：" + String(gps.latitude, 6) + ", " + String(gps.longitude, 6) + "\n";
    msg += "Google Maps：https://maps.google.com/?q=" +
           String(gps.latitude, 6) + "," + String(gps.longitude, 6) + "\n";
  }

  msg += "請確認使用者是否安全！";
  return sendAlert(NOTIFY_ALERT_GEOFENCE, msg);
}

NotifyResult notifySendMessage(const String &message) {
  return sendLinePush(message);
}

String notifyResultToString(NotifyResult result) {
  switch (result) {
    case NOTIFY_OK:             return "發送成功";
    case NOTIFY_CONNECT_FAILED: return "連線失敗";
    case NOTIFY_SEND_FAILED:    return "發送失敗";
    case NOTIFY_RATE_LIMITED:   return "速率限制";
    case NOTIFY_AUTH_FAILED:    return "認證失敗";
    case NOTIFY_THROTTLED:      return "同類型警報節流中";
    default:                    return "未知錯誤";
  }
}
