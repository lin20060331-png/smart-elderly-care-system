/*
 * firebase_sync.h - Firebase 資料同步模組標頭檔
 * 負責將感測器數據以 JSON 格式上傳至 Firebase Realtime Database
 *
 * 寫入路徑（依資料契約，elderId = USER_ID）：
 *   /users/{elderId}/latest             set   最新狀態
 *   /users/{elderId}/healthData/{push}  push  健康數據（僅在量測有效時）
 *   /users/{elderId}/location           set   最新定位（僅在 GPS 定位有效時）
 *   /users/{elderId}/fallEvents/{push}  push  跌倒事件
 *   /users/{elderId}/device             set   配對碼與韌體版本（開機連上 Firebase 後寫一次）
 * 讀取：
 *   /users/{elderId}/geofences          App 設定的圍欄（由 Cloud Functions 從 Firestore 同步）
 * timestamp 為 Unix 毫秒；時間未同步（傳入 0）時省略此欄位，由 Cloud Functions 補上
 */

#ifndef FIREBASE_SYNC_H
#define FIREBASE_SYNC_H

#include <Arduino.h>
#include "gps_module.h"
#include "health_monitor.h"
#include "geofence.h"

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

// 上傳定期資料：latest（必寫）、healthData（健康量測有效時）、location（GPS 有效時）
FirebaseStatus firebaseSyncData(
  const GpsData &gps,
  const HealthData &health,
  uint32_t steps,
  bool fallDetected,
  uint64_t timestampMs
);

// 上傳跌倒事件至 fallEvents（confidence 為 AI 信心度；-1 表示純閾值判定、未使用 AI）
FirebaseStatus firebaseSendFallEvent(
  const GpsData &gps,
  float confidence,
  uint64_t timestampMs
);

// 把配對碼寫到 /users/{elderId}/device，照護者在 App 綁定時由 Cloud Functions 比對
FirebaseStatus firebaseRegisterDevice();

// 下載 App 設定的圍欄（/users/{elderId}/geofences）。
// 成功回傳圍欄數量（0 = 沒有啟用中的圍欄），失敗回傳 -1
int firebaseFetchGeofences(GeofenceZone *zones, int maxZones);

// 取得狀態描述字串
String firebaseStatusToString(FirebaseStatus status);

#endif // FIREBASE_SYNC_H
