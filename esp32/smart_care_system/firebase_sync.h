/*
 * firebase_sync.h - Firebase 資料同步模組標頭檔
 * 負責將感測器數據以 JSON 格式上傳至 Firebase Realtime Database
 */

#ifndef FIREBASE_SYNC_H
#define FIREBASE_SYNC_H

#include <Arduino.h>
#include "gps_module.h"
#include "health_monitor.h"

// Firebase 連線狀態
enum FirebaseStatus {
  FB_OK,
  FB_CONNECT_FAILED,
  FB_AUTH_FAILED,
  FB_SEND_FAILED,
  FB_TIMEOUT
};

// 初始化 Firebase 連線
bool firebaseInit();

// 上傳完整的感測器資料
FirebaseStatus firebaseSyncData(
  const GpsData &gps,
  const HealthData &health,
  uint32_t steps,
  bool fallDetected,
  const String &timestamp
);

// 上傳緊急事件（跌倒、健康異常）
FirebaseStatus firebaseSendAlert(
  const String &alertType,
  const String &message,
  const GpsData &gps,
  const String &timestamp
);

// 取得狀態描述字串
String firebaseStatusToString(FirebaseStatus status);

#endif // FIREBASE_SYNC_H
