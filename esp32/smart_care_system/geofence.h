/*
 * geofence.h - 電子圍欄模組
 *
 * 圍欄由照護者在 App 設定，Cloud Functions 同步到 RTDB /users/{elderId}/geofences，
 * 裝置定期下載（見 firebase_sync）。還沒下載到之前使用 config.h 的預設圍欄。
 * 有多個圍欄時，在任一個圍欄內就算在安全範圍內。
 */

#ifndef GEOFENCE_H
#define GEOFENCE_H

#include <Arduino.h>
#include "gps_module.h"

#define GEOFENCE_MAX_ZONES 5

// 圍欄狀態
enum GeofenceStatus {
  GEO_INSIDE,       // 在任一圍欄內
  GEO_OUTSIDE,      // 不在任何圍欄內
  GEO_GPS_INVALID,  // GPS 資料無效，無法判定
  GEO_NO_ZONE       // 沒有啟用中的圍欄
};

struct GeofenceZone {
  double lat;
  double lng;
  double radiusM;
};

// 初始化（使用 config.h 的預設圍欄）
void geofenceInit();

// 換成新的圍欄清單（最多 GEOFENCE_MAX_ZONES 個；count 為 0 表示停用）
void geofenceSetZones(const GeofenceZone *zones, int count);

// 目前圍欄數量
int geofenceZoneCount();

// 判斷是否在安全範圍內
GeofenceStatus geofenceCheck(const GpsData &gps);

// 兩點距離（公尺，Haversine 公式）
double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2);

// 與最近一個圍欄中心的距離（公尺）；沒有圍欄或 GPS 無效時回傳 -1
double geofenceGetDistanceFromCenter(const GpsData &gps);

String geofenceStatusToString(GeofenceStatus status);

#endif // GEOFENCE_H
