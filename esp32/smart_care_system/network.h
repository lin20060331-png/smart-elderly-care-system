/*
 * network.h - 網路模組：WiFi + 校時 + Firebase + LINE
 * （原本的 wifi_manager、firebase_sync、notification 合併而來）
 *
 * Firebase 和 LINE 都用 ESP32 內建的 HTTPClient 走 HTTPS，共用同一個送出函式，
 * 不再使用 Firebase ESP32 Client 函式庫（那個函式庫很大，是燒不進去的主因）。
 *
 * config.h 的開關：
 *   ENABLE_WIFI = 0     不連網；Firebase、LINE 也一併停用
 *   ENABLE_FIREBASE = 0 不上傳，改把「原本要寫入的路徑與 JSON」印在序列埠
 *   ENABLE_LINE = 0     不發送，改把「原本要發送的訊息」印在序列埠
 *
 * Firebase 寫入路徑（elderId = USER_ID）：
 *   /users/{elderId}/latest             PUT   最新狀態（每 10 秒）
 *   /users/{elderId}/liveMotion         PUT   最近約 2 秒的加速度（每 2 秒，ENABLE_LIVE_MOTION）
 *   /users/{elderId}/healthData/{push}  POST  心率血氧（量測有效時）
 *   /users/{elderId}/location           PUT   最新定位（GPS 有效時）
 *   /users/{elderId}/fallEvents/{push}  POST  確認的跌倒事件
 *   /users/{elderId}/sosEvents/{push}   POST  長按按鈕求救
 *   /users/{elderId}/device             PUT   配對碼與韌體版本（連上後寫一次）
 * 讀取：
 *   /users/{elderId}/geofences          App 設定的圍欄
 *   /users/{elderId}/control            網頁上的 AI 開關（每 3 秒檢查）
 */

#ifndef NETWORK_H
#define NETWORK_H

#include <Arduino.h>
#include "location.h"
#include "health_monitor.h"
#include "fall_detection.h"

// 所有網路操作共用的結果
enum NetResult {
  NET_OK,
  NET_DISABLED,        // config.h 關掉了這個功能（內容已印在序列埠）
  NET_NO_WIFI,         // WiFi 沒連上
  NET_CONNECT_FAILED,  // 連不到伺服器 / 憑證驗證失敗
  NET_AUTH_FAILED,     // 金鑰或 token 錯誤（HTTP 401 / 403）
  NET_RATE_LIMITED,    // HTTP 429（LINE 每月額度用完也會是這個）
  NET_SEND_FAILED,     // 其他 HTTP 錯誤
  NET_THROTTLED        // 同類型警報 5 分鐘內發過，這次略過
};
const char *netResultToString(NetResult result);

// ---------------- WiFi 與時間 ----------------

void networkInit();       // 開機時呼叫：連 WiFi（最多等 WIFI_CONNECT_TIMEOUT_MS）、啟動校時
void networkLoop();       // loop() 每秒呼叫：斷線重連、連上後登記裝置
bool wifiIsConnected();
uint64_t timeGetEpochMs();  // 已校時則回傳 Unix 毫秒（UTC），否則 0
String timeGetFormatted();  // 已校時則回傳 "yyyy-MM-dd HH:mm:ss"（UTC+8），否則空字串

// ---------------- Firebase ----------------

NetResult firebaseSyncData(const GpsData &gps, const HealthData &health, uint32_t steps,
                           bool fallDetected, bool aiEnabled, uint64_t timestampMs);
// 上傳一段加速度；firstSeq 是第一筆的編號，網頁用它把前後兩段接起來
NetResult firebaseSendMotion(const MotionSample *samples, uint16_t count, uint32_t firstSeq,
                             uint64_t timestampMs);
// 讀取網頁上的 AI 開關；沒有設定過就是開
NetResult firebaseFetchAiSwitch(bool &enabled);
// confidence：AI 信心度，-1 表示閾值判斷；impactG：衝擊時的最大加速度（g）
NetResult firebaseSendFallEvent(const GpsData &gps, float confidence, float impactG,
                                uint64_t timestampMs);
NetResult firebaseSendSosEvent(const GpsData &gps, uint64_t timestampMs);
// 回傳圍欄數量（0 = 沒有圍欄），失敗或停用時回傳 -1（繼續用目前的圍欄）
int firebaseFetchGeofences(GeofenceZone *zones, int maxZones);

// ---------------- LINE ----------------

enum LineAlertType {   // 這幾種警報同類型每 ALERT_THROTTLE_MS 最多發一次
  LINE_ALERT_HEART_RATE = 0,
  LINE_ALERT_SPO2,
  LINE_ALERT_GEOFENCE,
  LINE_ALERT_TYPE_COUNT
};

// 跌倒與求救一律立即發送，不節流
NetResult lineSendFallAlert(const GpsData &gps, const String &timestamp, float confidence,
                            float impactG);
NetResult lineSendSosAlert(const GpsData &gps, const String &timestamp);
NetResult lineSendHealthAlert(LineAlertType type, const String &message, const GpsData &gps,
                              const String &timestamp);
NetResult lineSendGeofenceAlert(const GpsData &gps, const String &timestamp);

#endif // NETWORK_H
