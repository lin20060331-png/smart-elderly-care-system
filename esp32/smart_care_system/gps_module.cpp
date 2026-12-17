/*
 * gps_module.cpp - GPS 定位模組實作
 * 使用 HardwareSerial2 與 NEO-6M 模組通訊
 * TinyGPS++ 負責解析 NMEA 語句
 */

#include "gps_module.h"
#include "config.h"
#include <time.h>

// GPS 解析器實例
static TinyGPSPlus gpsParser;

// 使用 ESP32 的 Serial2（UART2）
static HardwareSerial gpsSerial(2);

// 最後一次有效的 GPS 資料（快取）
static GpsData lastValidData = {0.0, 0.0, 0.0, 0.0, 0, false};

void gpsInit() {
  // 預設接收緩衝只有 256 bytes，加大避免 NMEA 資料溢位（必須在 begin() 之前設定）
  gpsSerial.setRxBufferSize(1024);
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

  // 位置有效且資料夠新（age < GPS_MAX_FIX_AGE_MS）才視為有效定位；
  // TinyGPS++ 在失去定位後 isValid() 仍會維持 true，因此必須檢查 age()
  if (gpsParser.location.isValid() &&
      gpsParser.location.age() < GPS_MAX_FIX_AGE_MS) {
    data.latitude  = gpsParser.location.lat();
    data.longitude = gpsParser.location.lng();
    data.altitude  = gpsParser.altitude.isValid() ? gpsParser.altitude.meters() : 0.0;
    data.speed     = gpsParser.speed.isValid() ? gpsParser.speed.kmph() : 0.0;
    data.satellites = gpsParser.satellites.isValid() ? (int)gpsParser.satellites.value() : 0;
    data.isValid   = true;

    // 更新快取
    lastValidData = data;
  } else {
    // 尚未定位或定位已過期：保留上次座標供參考，但標記為無效
    data = lastValidData;
    data.speed = 0.0;
    data.isValid = false;
  }

  return data;
}

// 由公曆日期計算距 1970-01-01 的天數（Howard Hinnant 演算法，不受時區設定影響）
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= (m <= 2) ? 1 : 0;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

uint64_t gpsGetEpochMs() {
  // GPS 提供的是 UTC 時間；資料過舊則不採用
  if (!gpsParser.date.isValid() || !gpsParser.time.isValid()) return 0;
  if (gpsParser.time.age() > GPS_MAX_FIX_AGE_MS) return 0;
  if (gpsParser.date.year() < 2023) return 0; // 模組剛開機時可能回報錯誤日期

  int64_t days = daysFromCivil(gpsParser.date.year(),
                               gpsParser.date.month(),
                               gpsParser.date.day());
  int64_t sec = days * 86400LL +
                gpsParser.time.hour() * 3600LL +
                gpsParser.time.minute() * 60LL +
                gpsParser.time.second();
  // 加上 centisecond 與資料年齡，補償解析後經過的時間
  uint64_t ms = (uint64_t)sec * 1000ULL +
                (uint64_t)gpsParser.time.centisecond() * 10ULL +
                (uint64_t)gpsParser.time.age();
  return ms;
}

String gpsGetTimestamp() {
  // 將 GPS 的 UTC 時間轉為與 NTP 相同的本地時區（UTC+8），確保兩種來源一致
  uint64_t epochMs = gpsGetEpochMs();
  if (epochMs == 0) {
    // GPS 時間不可用，回傳空字串（由外部使用其他時間來源）
    return "";
  }

  time_t localSec = (time_t)(epochMs / 1000ULL) + NTP_GMT_OFFSET_SEC + NTP_DAYLIGHT_OFFSET_SEC;
  struct tm timeInfo;
  gmtime_r(&localSec, &timeInfo);

  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeInfo);
  return String(buf);
}
