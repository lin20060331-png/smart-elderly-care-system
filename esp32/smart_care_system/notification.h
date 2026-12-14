/*
 * notification.h - LINE Messaging API 通知模組標頭檔
 * 透過 LINE Messaging API（push 訊息）發送緊急警報給照護者
 * （舊版 LINE 權杖通知服務已於 2025-03-31 終止）
 *
 * 節流規則：健康、圍欄警報同類型每 ALERT_THROTTLE_MS（5 分鐘）最多發送一次；
 * 跌倒警報一律發送，不受節流限制（重複觸發由主程式的 FALL_ALERT_REARM_MS 控制）
 */

#ifndef NOTIFICATION_H
#define NOTIFICATION_H

#include <Arduino.h>
#include "gps_module.h"

// 通知結果
enum NotifyResult {
  NOTIFY_OK,
  NOTIFY_CONNECT_FAILED,
  NOTIFY_SEND_FAILED,
  NOTIFY_RATE_LIMITED,   // LINE API 回應 429
  NOTIFY_AUTH_FAILED,
  NOTIFY_THROTTLED       // 同類型警報 5 分鐘內已發送過，本次略過
};

// 警報類型（同類型警報每 ALERT_THROTTLE_MS 最多發送一次）
enum NotifyAlertType {
  NOTIFY_ALERT_FALL = 0,
  NOTIFY_ALERT_HEART_RATE,
  NOTIFY_ALERT_SPO2,
  NOTIFY_ALERT_GEOFENCE,
  NOTIFY_ALERT_TYPE_COUNT
};

// 初始化通知模組
void notificationInit();

// 發送跌倒警報（一律發送，不受 5 分鐘節流限制）
NotifyResult notifySendFallAlert(const GpsData &gps, const String &timestamp);

// 發送健康異常警報（type 為 NOTIFY_ALERT_HEART_RATE 或 NOTIFY_ALERT_SPO2）
NotifyResult notifySendHealthAlert(
  NotifyAlertType type,
  const String &message,
  const GpsData &gps,
  const String &timestamp
);

// 發送圍欄越界警報
NotifyResult notifySendGeofenceAlert(const GpsData &gps, const String &timestamp);

// 發送自訂訊息（不受警報節流限制）
NotifyResult notifySendMessage(const String &message);

// 取得結果描述字串
String notifyResultToString(NotifyResult result);

#endif // NOTIFICATION_H
