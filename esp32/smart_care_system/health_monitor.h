/*
 * health_monitor.h - 健康監測模組標頭檔
 * 使用 MAX30102 脈搏血氧感測器量測心率與血氧飽和度
 */

#ifndef HEALTH_MONITOR_H
#define HEALTH_MONITOR_H

#include <Arduino.h>

// 健康數據結構（無量測值時 heartRate / spO2 為 0，isValid 為 false）
struct HealthData {
  int heartRate;     // 心率（bpm），0 表示無有效量測
  int spO2;          // 血氧飽和度（%），0 表示無有效量測
  bool isValid;      // 心率與血氧皆有有效量測值
  bool isAbnormal;   // 是否異常（心率/血氧超出範圍）
};

// 初始化 MAX30102 感測器
bool healthMonitorInit();

// 輪詢感測器 FIFO（非阻塞），由 sensorTask 定期呼叫，間隔需小於 1 秒（FIFO 32 筆 @25Hz）
void healthMonitorUpdate();

// 取得目前的健康數據（心率 + 血氧），不會阻塞
HealthData healthMonitorRead();

// 檢查數據是否異常（心率或血氧任一異常）
bool healthIsAbnormal(const HealthData &data);

// 心率是否超出正常範圍（HEART_RATE_MIN ~ HEART_RATE_MAX）
bool healthIsHeartRateAbnormal(const HealthData &data);

// 血氧是否低於 SPO2_ALERT_THRESHOLD
bool healthIsSpO2Low(const HealthData &data);

// 取得異常描述字串
String healthGetAlertMessage(const HealthData &data);

#endif // HEALTH_MONITOR_H
