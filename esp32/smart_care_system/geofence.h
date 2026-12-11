/*
 * geofence.h - 電子圍欄模組標頭檔
 * 根據 GPS 座標判斷使用者是否超出預設安全範圍
 */

#ifndef GEOFENCE_H
#define GEOFENCE_H

#include <Arduino.h>
#include "gps_module.h"

// 圍欄狀態
enum GeofenceStatus {
  GEO_INSIDE,         // 在圍欄內
  GEO_OUTSIDE,        // 超出圍欄
  GEO_GPS_INVALID     // GPS 資料無效，無法判定
};

// 初始化電子圍欄（使用 config.h 中的預設中心點和半徑）
void geofenceInit();

// 設定圍欄中心點與半徑
void geofenceSetCenter(double lat, double lng, double radiusMeters);

// 檢查指定座標是否在圍欄內
GeofenceStatus geofenceCheck(const GpsData &gps);

// 計算兩點之間的距離（公尺），使用 Haversine 公式
double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2);

// 取得目前距離圍欄中心的距離（公尺）
double geofenceGetDistanceFromCenter(const GpsData &gps);

// 取得狀態描述字串
String geofenceStatusToString(GeofenceStatus status);

#endif // GEOFENCE_H
