/*
 * geofence.cpp - 電子圍欄模組實作
 * 用 Haversine 公式計算與每個圍欄中心的距離
 */

#include "geofence.h"
#include "config.h"
#include <math.h>

static GeofenceZone zones[GEOFENCE_MAX_ZONES];
static int zoneCount = 0;

static double toRadians(double degrees) {
  return degrees * M_PI / 180.0;
}

void geofenceInit() {
  GeofenceZone def = {GEOFENCE_CENTER_LAT, GEOFENCE_CENTER_LNG, GEOFENCE_RADIUS_M};
  geofenceSetZones(&def, 1);
}

void geofenceSetZones(const GeofenceZone *newZones, int count) {
  if (count < 0) count = 0;
  if (count > GEOFENCE_MAX_ZONES) count = GEOFENCE_MAX_ZONES;

  zoneCount = count;
  for (int i = 0; i < count; i++) {
    zones[i] = newZones[i];
    Serial.printf("[圍欄] #%d 中心(%.6f, %.6f)，半徑 %.0f 公尺\n",
                  i + 1, zones[i].lat, zones[i].lng, zones[i].radiusM);
  }
  if (count == 0) {
    Serial.println("[圍欄] 沒有啟用中的圍欄");
  }
}

int geofenceZoneCount() {
  return zoneCount;
}

double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2) {
  // a = sin²(Δlat/2) + cos(lat1)·cos(lat2)·sin²(Δlng/2)，d = R·2·atan2(√a, √(1−a))
  double dLat = toRadians(lat2 - lat1);
  double dLng = toRadians(lng2 - lng1);

  double a = sin(dLat / 2.0) * sin(dLat / 2.0) +
             cos(toRadians(lat1)) * cos(toRadians(lat2)) *
             sin(dLng / 2.0) * sin(dLng / 2.0);
  double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));

  return EARTH_RADIUS_M * c;
}

GeofenceStatus geofenceCheck(const GpsData &gps) {
  if (!gps.isValid) return GEO_GPS_INVALID;
  if (zoneCount == 0) return GEO_NO_ZONE;

  for (int i = 0; i < zoneCount; i++) {
    double d = geofenceCalcDistance(gps.latitude, gps.longitude, zones[i].lat, zones[i].lng);
    if (d <= zones[i].radiusM) return GEO_INSIDE;
  }
  return GEO_OUTSIDE;
}

double geofenceGetDistanceFromCenter(const GpsData &gps) {
  if (!gps.isValid || zoneCount == 0) return -1.0;

  double nearest = -1.0;
  for (int i = 0; i < zoneCount; i++) {
    double d = geofenceCalcDistance(gps.latitude, gps.longitude, zones[i].lat, zones[i].lng);
    if (nearest < 0 || d < nearest) nearest = d;
  }
  return nearest;
}

String geofenceStatusToString(GeofenceStatus status) {
  switch (status) {
    case GEO_INSIDE:      return "安全區域內";
    case GEO_OUTSIDE:     return "超出安全範圍";
    case GEO_GPS_INVALID: return "GPS 無訊號";
    case GEO_NO_ZONE:     return "未設定圍欄";
    default:              return "未知";
  }
}
