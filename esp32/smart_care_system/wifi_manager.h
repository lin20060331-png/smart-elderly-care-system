/*
 * wifi_manager.h - WiFi 連線管理模組標頭檔
 * 提供 WiFi 連線、斷線自動重連、狀態查詢等功能
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>

// 初始化 WiFi 並嘗試連線
bool wifiInit();

// 檢查 WiFi 是否已連線
bool wifiIsConnected();

// 嘗試重新連線（非阻塞式，會記錄上次嘗試時間）
bool wifiReconnect();

// 確保 WiFi 連線（自動判斷是否需要重連）
void wifiEnsureConnection();

// 取得目前 IP 位址字串
String wifiGetIP();

// 啟動 NTP 時間同步（非阻塞；WiFi 每次連上/重連後都應呼叫）
void wifiInitTime();

// 系統時間是否已由 NTP 同步
bool wifiIsTimeSynced();

// 取得目前 Unix 時間（毫秒，UTC）；尚未同步時回傳 0
uint64_t wifiGetEpochMs();

// 取得格式化的本地時間字串（UTC+8，yyyy-MM-dd HH:mm:ss）；未同步時回傳「時間未同步」
String wifiGetFormattedTime();

#endif // WIFI_MANAGER_H
