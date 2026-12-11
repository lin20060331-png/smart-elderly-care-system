/*
 * gps_module.cpp - GPS 定位模組實作
 * 使用 HardwareSerial2 與 NEO-6M 模組通訊
 * TinyGPS++ 負責解析 NMEA 語句
 */

#include "gps_module.h"
#include "config.h"

// GPS 解析器實例
static TinyGPSPlus gpsParser;

// 使用 ESP32 的 Serial2（UART2）
static HardwareSerial gpsSerial(2);

// 最後一次有效的 GPS 資料（快取）
static GpsData lastValidData = {0.0, 0.0, 0.0, 0.0, 0, false};

void gpsInit() {
  // 初始化 GPS 序列埠，指定 RX/TX 引腳
  gpsSerial.begin(GPS_BAUD_RATE, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  Serial.println("[GPS] 模組初始化完成，等待衛星訊號...");
}

void gpsUpdate() {
  // 持續讀取序列埠資料並餵給 TinyGPS++ 解析
  // 這個函式需要頻繁呼叫，以免錯過 NMEA 語句
  unsigned long startMs = millis();
  while (gpsSerial.available() > 0) {
    char c = gpsSerial.read();
    gpsParser.encode(c);

    // 避免在此函式中花費太多時間（最多 10ms）
    if (millis() - startMs > 10) break;
  }
}

GpsData gpsGetData() {
  GpsData data;

  // 檢查 GPS 位置資料是否已更新且有效
  if (gpsParser.location.isValid() && gpsParser.location.isUpdated()) {
    data.latitude  = gpsParser.location.lat();
    data.longitude = gpsParser.location.lng();
    data.altitude  = gpsParser.altitude.isValid() ? gpsParser.altitude.meters() : 0.0;
    data.speed     = gpsParser.speed.isValid() ? gpsParser.speed.kmph() : 0.0;
    data.satellites = gpsParser.satellites.isValid() ? gpsParser.satellites.value() : 0;
    data.isValid   = true;

    // 更新快取
    lastValidData = data;
  } else if (gpsParser.location.isValid()) {
    // 位置有效但尚未更新，使用目前值
    data.latitude  = gpsParser.location.lat();
    data.longitude = gpsParser.location.lng();
    data.altitude  = gpsParser.altitude.isValid() ? gpsParser.altitude.meters() : 0.0;
    data.speed     = gpsParser.speed.isValid() ? gpsParser.speed.kmph() : 0.0;
    data.satellites = gpsParser.satellites.isValid() ? gpsParser.satellites.value() : 0;
    data.isValid   = true;
    lastValidData = data;
  } else {
    // GPS 尚未定位，回傳上次有效資料（若有）
    data = lastValidData;
  }

  return data;
}

String gpsGetTimestamp() {
  // 嘗試從 GPS 取得 UTC 時間並格式化
  if (gpsParser.date.isValid() && gpsParser.time.isValid()) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
             gpsParser.date.year(),
             gpsParser.date.month(),
             gpsParser.date.day(),
             gpsParser.time.hour(),
             gpsParser.time.minute(),
             gpsParser.time.second());
    return String(buf);
  }

  // GPS 時間不可用，回傳空字串（由外部使用 NTP 時間代替）
  return "";
}
