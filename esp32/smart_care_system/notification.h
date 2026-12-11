/*
 * notification.h - LINE Notify 通知模組標頭檔
 * 透過 LINE Notify API 發送緊急警報給照護者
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
  NOTIFY_RATE_LIMITED,
  NOTIFY_AUTH_FAILED
};

// 初始化通知模組
void notificationInit();

// 發送跌倒警報
NotifyResult notifySendFallAlert(const GpsData &gps, const String &timestamp);

// 發送健康異常警報
NotifyResult notifySendHealthAlert(
  const String &message,
  const GpsData &gps,
  const String &timestamp
);

// 發送圍欄越界警報
NotifyResult notifySendGeofenceAlert(const GpsData &gps, const String &timestamp);

// 發送自訂訊息
NotifyResult notifySendMessage(const String &message);

// 取得結果描述字串
String notifyResultToString(NotifyResult result);

#endif // NOTIFICATION_H
