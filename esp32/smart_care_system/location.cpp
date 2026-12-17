/*
 * location.cpp - 定位模組實作：GPS（NEO-6M）+ 電子圍欄
 */

#include "location.h"
#include "config.h"
#include <math.h>
#include <time.h>

// =====================================================================
// GPS
// =====================================================================
#if ENABLE_GPS

#include <TinyGPS++.h>
#include <HardwareSerial.h>

static TinyGPSPlus gpsParser;
static HardwareSerial gpsSerial(2);  // ESP32 的 UART2
static GpsData lastValidData = {0.0, 0.0, 0.0, 0.0, 0, false};

void gpsInit() {
  // 預設接收緩衝只有 256 bytes，加大避免 NMEA 資料溢位（要在 begin() 之前設定）
  gpsSerial.setRxBufferSize(1024);
  gpsSerial.begin(GPS_BAUD_RATE, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  Serial.println("[GPS] 初始化完成，等待衛星訊號（室內通常定不到位）");
}

void gpsUpdate() {
  unsigned long startMs = millis();
  while (gpsSerial.available() > 0) {
    gpsParser.encode(gpsSerial.read());
    if (millis() - startMs > 10) break;  // 一次最多花 10 ms
  }
}

GpsData gpsGetData() {
  GpsData data;
  // TinyGPS++ 失去定位後 isValid() 仍是 true，所以還要檢查 age()
  if (gpsParser.location.isValid() && gpsParser.location.age() < GPS_MAX_FIX_AGE_MS) {
    data.latitude   = gpsParser.location.lat();
    data.longitude  = gpsParser.location.lng();
    data.altitude   = gpsParser.altitude.isValid() ? gpsParser.altitude.meters() : 0.0;
    data.speed      = gpsParser.speed.isValid() ? gpsParser.speed.kmph() : 0.0;
    data.satellites = gpsParser.satellites.isValid() ? (int)gpsParser.satellites.value() : 0;
    data.isValid    = true;
    lastValidData = data;
  } else {
    data = lastValidData;
    data.speed = 0.0;
    data.isValid = false;
  }
  return data;
}

// 公曆日期距 1970-01-01 的天數（Howard Hinnant 演算法，不受時區設定影響）
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= (m <= 2) ? 1 : 0;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

uint64_t gpsGetEpochMs() {
  if (!gpsParser.date.isValid() || !gpsParser.time.isValid()) return 0;
  if (gpsParser.time.age() > GPS_MAX_FIX_AGE_MS) return 0;
  if (gpsParser.date.year() < 2023) return 0;  // 剛開機可能回報錯誤日期

  int64_t days = daysFromCivil(gpsParser.date.year(), gpsParser.date.month(),
                               gpsParser.date.day());
  int64_t sec = days * 86400LL + gpsParser.time.hour() * 3600LL +
                gpsParser.time.minute() * 60LL + gpsParser.time.second();
  return (uint64_t)sec * 1000ULL + (uint64_t)gpsParser.time.centisecond() * 10ULL +
         (uint64_t)gpsParser.time.age();
}

#else  // ENABLE_GPS == 0：沒有 GPS，永遠回報「沒有定位」

void gpsInit() {
  Serial.println("[GPS] 已停用（config.h 的 ENABLE_GPS = 0）");
}
void gpsUpdate() {}
GpsData gpsGetData() {
  GpsData data = {0.0, 0.0, 0.0, 0.0, 0, false};
  return data;
}
uint64_t gpsGetEpochMs() { return 0; }

#endif // ENABLE_GPS

String gpsGetTimestamp() {
  uint64_t epochMs = gpsGetEpochMs();
  if (epochMs == 0) return "";

  time_t localSec = (time_t)(epochMs / 1000ULL) + NTP_GMT_OFFSET_SEC + NTP_DAYLIGHT_OFFSET_SEC;
  struct tm timeInfo;
  gmtime_r(&localSec, &timeInfo);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeInfo);
  return String(buf);
}

// =====================================================================
// 電子圍欄
// =====================================================================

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
  if (count == 0) Serial.println("[圍欄] 沒有啟用中的圍欄");
}

// Haversine 公式
double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2) {
  double dLat = toRadians(lat2 - lat1);
  double dLng = toRadians(lng2 - lng1);
  double a = sin(dLat / 2.0) * sin(dLat / 2.0) +
             cos(toRadians(lat1)) * cos(toRadians(lat2)) * sin(dLng / 2.0) * sin(dLng / 2.0);
  return EARTH_RADIUS_M * 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
}

GeofenceStatus geofenceCheck(const GpsData &gps) {
  if (!gps.isValid) return GEO_GPS_INVALID;
  if (zoneCount == 0) return GEO_NO_ZONE;
  for (int i = 0; i < zoneCount; i++) {
    if (geofenceCalcDistance(gps.latitude, gps.longitude, zones[i].lat, zones[i].lng) <=
        zones[i].radiusM) {
      return GEO_INSIDE;
    }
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
