/*
 * gps_module.h - GPS 定位模組標頭檔
 * 使用 NEO-6M GPS 模組透過 TinyGPS++ 解析 NMEA 資料
 */

#ifndef GPS_MODULE_H
#define GPS_MODULE_H

#include <Arduino.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

// GPS 資料結構
struct GpsData {
  double latitude;
  double longitude;
  double altitude;
  double speed;     // 速度（公里/時）
  int satellites;   // 衛星數量
  bool isValid;     // 資料是否有效
};

// 初始化 GPS 模組（設定序列埠與鮑率）
void gpsInit();

// 更新 GPS 資料（需在迴圈中持續呼叫以餵入序列資料）
void gpsUpdate();

// 取得目前 GPS 資料
GpsData gpsGetData();

// 取得格式化的時間字串（yyyy-MM-dd HH:mm:ss）
String gpsGetTimestamp();

#endif // GPS_MODULE_H
