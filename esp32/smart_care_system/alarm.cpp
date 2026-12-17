/*
 * alarm.cpp - 按鈕 + 蜂鳴器 + LED 實作
 */

#include "alarm.h"
#include "config.h"

const char *alarmEventToString(AlarmEvent event) {
  switch (event) {
    case ALARM_EVT_SOS:            return "長按求救";
    case ALARM_EVT_FALL_CONFIRMED: return "跌倒確認（沒有取消）";
    case ALARM_EVT_FALL_CANCELLED: return "跌倒已取消（誤報）";
    case ALARM_EVT_SILENCED:       return "警報已停止";
    default:                       return "無";
  }
}

#if ENABLE_BUTTON

enum AlarmState { STATE_IDLE, STATE_COUNTDOWN, STATE_ALERTING };

static AlarmState state = STATE_IDLE;
static unsigned long stateStartMs = 0;

bool alarmIsIdle() {
  return state == STATE_IDLE;
}

static void enterState(AlarmState s) {
  state = s;
  stateStartMs = millis();
}

// 按鈕去彈跳
static bool stablePressed = false;
static bool lastRawPressed = false;
static unsigned long rawChangedMs = 0;
static unsigned long pressStartMs = 0;
static bool longPressFired = false;

static void setOutputs(bool buzzerOn, bool ledOn) {
  digitalWrite(BUZZER_PIN, buzzerOn ? BUZZER_ACTIVE_LEVEL : !BUZZER_ACTIVE_LEVEL);
  digitalWrite(LED_PIN, ledOn ? LED_ACTIVE_LEVEL : !LED_ACTIVE_LEVEL);
}

void alarmInit() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);  // 沒按 = HIGH，按下 = LOW
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  setOutputs(false, false);

  // 開機短嗶一聲、閃一下，確認接線正常
  setOutputs(true, true);
  delay(100);
  setOutputs(false, false);
  Serial.printf("[按鈕] 初始化完成：按鈕 GPIO%d、蜂鳴器 GPIO%d、LED GPIO%d\n", BUTTON_PIN,
                BUZZER_PIN, LED_PIN);
}

void alarmStartFallCountdown() {
  if (state != STATE_IDLE) return;
  enterState(STATE_COUNTDOWN);
  Serial.printf("[按鈕] 偵測到跌倒，%d 秒內按一下按鈕可取消\n", (int)(FALL_CANCEL_WINDOW_MS / 1000));
}

AlarmEvent alarmUpdate() {
  unsigned long now = millis();
  AlarmEvent event = ALARM_EVT_NONE;

  // ---- 讀按鈕（去彈跳）----
  bool raw = (digitalRead(BUTTON_PIN) == LOW);
  if (raw != lastRawPressed) {
    lastRawPressed = raw;
    rawChangedMs = now;
  }
  bool pressEdge = false;
  if (now - rawChangedMs >= BUTTON_DEBOUNCE_MS && raw != stablePressed) {
    stablePressed = raw;
    if (stablePressed) {
      pressEdge = true;
      pressStartMs = now;
      longPressFired = false;
    }
  }

  // ---- 狀態機 ----
  switch (state) {
    case STATE_IDLE:
      if (stablePressed && !longPressFired && now - pressStartMs >= SOS_LONG_PRESS_MS) {
        longPressFired = true;
        enterState(STATE_ALERTING);
        event = ALARM_EVT_SOS;
      }
      break;

    case STATE_COUNTDOWN:
      if (pressEdge) {
        longPressFired = true;  // 這次按壓已經用掉了，不要接著算成長按求救
        enterState(STATE_IDLE);
        event = ALARM_EVT_FALL_CANCELLED;
      } else if (now - stateStartMs >= FALL_CANCEL_WINDOW_MS) {
        enterState(STATE_ALERTING);
        event = ALARM_EVT_FALL_CONFIRMED;
      }
      break;

    case STATE_ALERTING:
      // 只認「新的一次按下」，長按求救放開手時不會馬上被當成停止
      if (pressEdge) {
        longPressFired = true;
        enterState(STATE_IDLE);
        event = ALARM_EVT_SILENCED;
      } else if (now - stateStartMs >= ALARM_AUTO_STOP_MS) {
        enterState(STATE_IDLE);
        Serial.println("[按鈕] 警報響滿 60 秒，自動停止");
      }
      break;
  }

  // ---- 蜂鳴器與 LED ----
  unsigned long t = now - stateStartMs;
  switch (state) {
    case STATE_IDLE:
      setOutputs(false, false);
      break;
    case STATE_COUNTDOWN:
      setOutputs(t % 1000 < 100, t % 250 < 125);  // 每秒嗶一聲、LED 快閃
      break;
    case STATE_ALERTING:
      setOutputs(t % 1000 < 500, true);           // 間歇長鳴、LED 恆亮
      break;
  }

  return event;
}

#else  // ENABLE_BUTTON == 0：沒有按鈕，跌倒直接確認

static bool fallPending = false;

void alarmInit() {
  Serial.println("[按鈕] 已停用（ENABLE_BUTTON = 0）：跌倒會直接確認，無法取消或手動求救");
}

void alarmStartFallCountdown() {
  fallPending = true;
}

bool alarmIsIdle() {
  return !fallPending;
}

AlarmEvent alarmUpdate() {
  if (fallPending) {
    fallPending = false;
    return ALARM_EVT_FALL_CONFIRMED;
  }
  return ALARM_EVT_NONE;
}

#endif // ENABLE_BUTTON
