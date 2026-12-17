/*
 * location.h - 定位模組：GPS（NEO-6M）+ 電子圍欄
 * （原本的 gps_module 與 geofence 合併而來）
 *
 * GPS：TinyGPS++ 解析 NEO-6M 的 NMEA 資料。config.h 的 ENABLE_GPS = 0 時不編譯，
 *      所有函式回報「沒有定位」，也不需要安裝 TinyGPS++。
 * 圍欄：圍欄由照護者在 App 設定，經 Firebase 下載到裝置；還沒下載到之前用 config.h 的預設圍欄。
 *       有多個圍欄時，在任一個圍欄內就算在安全範圍內。
 */

#ifndef LOCATION_H
#define LOCATION_H

#include <Arduino.h>

// ---------------- GPS ----------------

struct GpsData {
  double latitude;
  double longitude;
  double altitude;
  double speed;     // 公里/時
  int satellites;
  bool isValid;     // 定位有效且夠新
};

void gpsInit();
// 把序列埠收到的資料餵給解析器；要頻繁呼叫（sensorTask 每 20 ms 一次）
void gpsUpdate();
// 目前定位；超過 GPS_MAX_FIX_AGE_MS 沒更新時 isValid = false，座標保留最後一次的位置
GpsData gpsGetData();
// GPS 的 Unix 時間（毫秒，UTC）；不可用時回傳 0
uint64_t gpsGetEpochMs();
// GPS 時間換成 UTC+8 的字串；不可用時回傳空字串
String gpsGetTimestamp();

// ---------------- 電子圍欄 ----------------

#define GEOFENCE_MAX_ZONES 5

enum GeofenceStatus {
  GEO_INSIDE,       // 在任一圍欄內
  GEO_OUTSIDE,      // 不在任何圍欄內
  GEO_GPS_INVALID,  // 沒有定位，無法判斷
  GEO_NO_ZONE       // 沒有啟用中的圍欄
};

struct GeofenceZone {
  double lat;
  double lng;
  double radiusM;
};

void geofenceInit();                                       // 先用 config.h 的預設圍欄
void geofenceSetZones(const GeofenceZone *zones, int count); // count = 0 表示停用
GeofenceStatus geofenceCheck(const GpsData &gps);
double geofenceCalcDistance(double lat1, double lng1, double lat2, double lng2); // 公尺
double geofenceGetDistanceFromCenter(const GpsData &gps);  // 離最近圍欄中心；無法計算時 -1

#endif // LOCATION_H
