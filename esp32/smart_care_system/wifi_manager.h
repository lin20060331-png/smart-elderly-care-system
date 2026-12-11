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

// 初始化 NTP 時間同步
void wifiInitTime();

// 取得格式化的本地時間字串
String wifiGetFormattedTime();

#endif // WIFI_MANAGER_H
