/*
 * alarm.h - 按鈕 + 蜂鳴器 + LED
 *
 * 狀態：
 *   待命    LED 滅、蜂鳴器安靜。長按按鈕 2 秒 → 求救（進入「警報中」）
 *   倒數中  偵測到跌倒後進入，LED 快閃、蜂鳴器每秒嗶一聲，持續 15 秒
 *           期間按一下按鈕 → 取消（誤報）；15 秒沒人按 → 確認跌倒（進入「警報中」）
 *   警報中  LED 恆亮、蜂鳴器間歇長鳴。按一下按鈕或 60 秒後停止
 *
 * 所有函式都只在 sensorTask（每 20 ms）呼叫，不需要上鎖。
 * config.h 的 ENABLE_BUTTON = 0 時沒有按鈕可按：跌倒會直接確認，也無法手動求救。
 */

#ifndef ALARM_H
#define ALARM_H

#include <Arduino.h>

enum AlarmEvent {
  ALARM_EVT_NONE,
  ALARM_EVT_SOS,             // 長按按鈕求救
  ALARM_EVT_FALL_CONFIRMED,  // 跌倒倒數結束，沒有人取消
  ALARM_EVT_FALL_CANCELLED,  // 倒數期間按下按鈕（誤報）
  ALARM_EVT_SILENCED         // 警報中按下按鈕停止
};

void alarmInit();
// 每 20 ms 呼叫一次：讀按鈕、更新蜂鳴器與 LED，回傳這一次發生的事件
AlarmEvent alarmUpdate();
// 偵測到跌倒時呼叫，開始 15 秒取消倒數
void alarmStartFallCountdown();
// 待命狀態（沒有倒數、沒有在響）
bool alarmIsIdle();
const char *alarmEventToString(AlarmEvent event);

#endif // ALARM_H
