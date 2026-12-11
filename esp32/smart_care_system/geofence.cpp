/*
 * geofence.cpp - 電子圍欄模組實作
 * 使用 Haversine 公式計算 GPS 座標間的球面距離
 * 判斷使用者是否超出預設的安全範圍
 */

#include "geofence.h"
#include "config.h"
#include <math.h>

// 圍欄參數（可動態調整）
static double fenceCenterLat = GEOFENCE_CENTER_LAT;
static double fenceCenterLng = GEOFENCE_CENTER_LNG;
static double fenceRadiusM   = GEOFENCE_RADIUS_M;

// 上次的圍欄狀態（用於偵測狀態變化）
static GeofenceStatus lastStatus = GEO_GPS_INVALID;

// 角度轉弧度
static double toRadians(double degrees) {
  return degrees * M_PI / 180.0;
}

void geofenceInit() {
  fenceCenterLat = GEOFENCE_CENTER_LAT;
  fenceCenterLng = GEOFENCE_CENTER_LNG;
  fenceRadiusM   = GEOFENCE_RADIUS_M;
  lastStatus     = GEO_GPS_INVALID;

  Serial.printf("[圍欄] 初始化完成：中心(%.6f, %.6f)，半徑 %.0f 公尺\n",
                fenceCenterLat, fenceCenterLng, fenceRadiusM);
}

void geofenceSetCenter(double lat, double lng, double radiusMeters) {
  fenceCenterLat = lat;
  fenceCenterLng = lng;
  fenceRadiusM   = radiusMeters;

  Serial.printf("[圍欄] 已更新：中心(%.6f, %.6f)，半徑 %.0f 公尺\n",
                lat, lng, radiusMeters);
}

double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2) {
  /*
   * Haversine 公式：計算地球表面兩點之間的大圓距離
   *
   * a = sin²(Δlat/2) + cos(lat1) × cos(lat2) × sin²(Δlng/2)
   * c = 2 × atan2(√a, √(1-a))
   * d = R × c
   */

  double dLat = toRadians(lat2 - lat1);
  double dLng = toRadians(lng2 - lng1);

  double a = sin(dLat / 2.0) * sin(dLat / 2.0) +
             cos(toRadians(lat1)) * cos(toRadians(lat2)) *
             sin(dLng / 2.0) * sin(dLng / 2.0);

  double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));

  return EARTH_RADIUS_M * c;
}

GeofenceStatus geofenceCheck(const GpsData &gps) {
  // GPS 資料無效時無法判斷
  if (!gps.isValid) {
    return GEO_GPS_INVALID;
  }

  // 計算使用者與圍欄中心的距離
  double distance = geofenceCalcDistance(
    gps.latitude, gps.longitude,
    fenceCenterLat, fenceCenterLng
  );

  GeofenceStatus currentStatus;
  if (distance <= fenceRadiusM) {
    currentStatus = GEO_INSIDE;
  } else {
    currentStatus = GEO_OUTSIDE;
    Serial.printf("[圍欄] 使用者超出範圍！距離中心 %.1f 公尺（限制 %.0f 公尺）\n",
                  distance, fenceRadiusM);
  }

  // 偵測狀態變化（從內到外）
  if (lastStatus == GEO_INSIDE && currentStatus == GEO_OUTSIDE) {
    Serial.println("[圍欄] ⚠ 狀態變化：使用者剛離開安全區域！");
  } else if (lastStatus == GEO_OUTSIDE && currentStatus == GEO_INSIDE) {
    Serial.println("[圍欄] ✓ 使用者已返回安全區域");
  }

  lastStatus = currentStatus;
  return currentStatus;
}

double geofenceGetDistanceFromCenter(const GpsData &gps) {
  if (!gps.isValid) return -1.0;

  return geofenceCalcDistance(
    gps.latitude, gps.longitude,
    fenceCenterLat, fenceCenterLng
  );
}

String geofenceStatusToString(GeofenceStatus status) {
  switch (status) {
    case GEO_INSIDE:      return "安全區域內";
    case GEO_OUTSIDE:     return "超出安全範圍";
    case GEO_GPS_INVALID: return "GPS 無訊號";
    default:              return "未知";
  }
}
