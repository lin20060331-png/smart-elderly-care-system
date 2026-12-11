/*
 * health_monitor.h - 健康監測模組標頭檔
 * 使用 MAX30102 脈搏血氧感測器量測心率與血氧飽和度
 */

#ifndef HEALTH_MONITOR_H
#define HEALTH_MONITOR_H

#include <Arduino.h>

// 健康數據結構
struct HealthData {
  int heartRate;     // 心率（bpm）
  int spO2;          // 血氧飽和度（%）
  bool isValid;      // 數據是否有效
  bool isAbnormal;   // 是否異常（心率/血氧超出範圍）
};

// 初始化 MAX30102 感測器
bool healthMonitorInit();

// 讀取一次健康數據（心率 + 血氧）
HealthData healthMonitorRead();

// 檢查數據是否異常
bool healthIsAbnormal(const HealthData &data);

// 取得異常描述字串
String healthGetAlertMessage(const HealthData &data);

#endif // HEALTH_MONITOR_H
