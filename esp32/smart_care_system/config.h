/*
 * config.h - 所有設定都在這裡
 * 智慧長照系統 - ESP32
 *
 * 第一次使用：先看「1. 功能開關」，沒有的硬體設成 0，
 * 用到網路功能時再填「3. 網路與帳號」。
 */

#ifndef CONFIG_H
#define CONFIG_H

// 自己的 WiFi、Firebase 密鑰寫在同資料夾的 secrets.h（.gitignore 已排除，不會上傳到 GitHub）。
// secrets.h 有定義的項目會優先，沒有的才用下面的預設值。
#if __has_include("secrets.h")
#include "secrets.h"
#endif

// =====================================================================
// 1. 功能開關（1 = 開，0 = 關）
//    關掉的功能不會編譯進去，也不用安裝它的函式庫，程式會比較小。
// =====================================================================

// --- 硬體 ---
// MPU6050（跌倒偵測、計步）一律開啟，是系統的核心
#define ENABLE_BUTTON   1   // 緊急按鈕 + 蜂鳴器 + LED（長按求救、跌倒後可按掉誤報）
#define ENABLE_HEALTH   0   // MAX30102 心率血氧（需要 SparkFun MAX3010x 函式庫）
#define ENABLE_GPS      0   // NEO-6M GPS 與電子圍欄（需要 TinyGPS++ 函式庫）

// --- AI ---
// 1：用 SisFall 訓練的模型確認跌倒（需要 fall_detection_model.h 與 TensorFlowLite_ESP32 函式庫）
// 0：只用閾值（撞擊後接近靜止就判定跌倒），誤報較多，但不用裝 TFLite
#define ENABLE_AI       1

// --- 網路 ---
// 關掉時，原本要上傳 Firebase / 發送 LINE 的內容會印在序列埠，方便先檢查資料
#ifndef ENABLE_WIFI
#define ENABLE_WIFI     0   // WiFi 與 NTP 校時（下面兩項需要它）
#endif
#ifndef ENABLE_FIREBASE
#define ENABLE_FIREBASE 0   // 上傳到 Firebase Realtime Database
#endif
#define ENABLE_LINE     0   // ESP32 直接發 LINE。LINE 已改由雲端函式發，保持 0，否則會收到兩次

// 每 2 秒上傳加速度曲線，給 dashboard/ 的實機資料網頁即時顯示（會持續使用手機熱點的流量，不需要時設成 0）
#define ENABLE_LIVE_MOTION 1

// --- 除錯 ---
#define DEBUG_PRINT_SENSORS 1      // 每秒把感測器讀數印在序列埠
#define SENSOR_PRINT_INTERVAL_MS 1000
#define DEBUG_SERIAL_COMMANDS 1    // 在序列埠輸入 f 模擬一次跌倒（測試倒數與取消用）

// =====================================================================
// 2. 使用者資訊
// =====================================================================
#define USER_ID "U001"
// 配對碼：照護者在 App 綁定這位長者時要輸入同一組碼（app_config.dart 的 ELDER_PAIRING_CODE）
#ifndef PAIRING_CODE
#define PAIRING_CODE "YOUR_PAIRING_CODE"
#endif
#define FIRMWARE_VERSION "2.0"

// =====================================================================
// 3. 網路與帳號（真正的值寫在 secrets.h，不要寫在這裡）
// =====================================================================

// WiFi（ESP32 只支援 2.4 GHz）
#ifndef WIFI_SSID
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#endif
// 第二個 WiFi（可不填）：第一個連不上時換這個，兩個輪流試。密碼空白就不使用
#ifndef WIFI_SSID_2
#define WIFI_SSID_2 ""
#define WIFI_PASSWORD_2 ""
#endif
#define WIFI_CONNECT_TIMEOUT_MS 15000    // 開機時每個 WiFi 最多等多久
#define WIFI_RECONNECT_INTERVAL_MS 15000 // 斷線後多久重試一次

// Firebase Realtime Database
// FIREBASE_HOST 只填網域，不要 https:// 也不要結尾的 /，例如：
//   your-project-default-rtdb.asia-southeast1.firebasedatabase.app
// FIREBASE_AUTH：Firebase Console → 專案設定 → 服務帳戶 → 資料庫密鑰
#define FIREBASE_HOST "smartcaresystem-d817d-default-rtdb.asia-southeast1.firebasedatabase.app"
#ifndef FIREBASE_AUTH
#define FIREBASE_AUTH "YOUR_FIREBASE_DATABASE_SECRET"
#endif
#define FIREBASE_PATH "/users/" USER_ID

// LINE Messaging API（LINE Developers Console 的 Messaging API 頻道）
#ifndef LINE_CHANNEL_ACCESS_TOKEN
#define LINE_CHANNEL_ACCESS_TOKEN "YOUR_LINE_CHANNEL_ACCESS_TOKEN"
#define LINE_TARGET_ID "YOUR_LINE_USER_OR_GROUP_ID" // 接收者 userId（U 開頭）或 groupId
#endif
#define LINE_PUSH_URL "https://api.line.me/v2/bot/message/push"
#define ALERT_THROTTLE_MS 300000UL       // 健康、圍欄警報同類型最短間隔（5 分鐘）

#define HTTP_TIMEOUT_MS 5000             // 每次 HTTPS 請求的逾時

// NTP 校時
#define NTP_SERVER "pool.ntp.org"
#define NTP_GMT_OFFSET_SEC 28800         // UTC+8；GPS 的 UTC 時間也會套用
#define NTP_DAYLIGHT_OFFSET_SEC 0
#define NTP_VALID_EPOCH_SEC 1700000000UL // 系統時間大於這個值（2023-11）才算已校時

// =====================================================================
// 4. 腳位
// =====================================================================

// I2C：MPU6050 與 MAX30102 共用
#define I2C_SDA_PIN 21
#define I2C_SCL_PIN 22
#define MPU6050_ADDR 0x68

// 按鈕、蜂鳴器、LED
#define BUTTON_PIN 27        // 按鈕一腳接 GPIO27、一腳接 GND（使用內建上拉電阻）
#define BUZZER_PIN 26        // 蜂鳴器 + 接 GPIO26、- 接 GND
#define LED_PIN 25           // LED 經 220Ω 電阻接 GPIO25、另一腳接 GND
#define BUZZER_PASSIVE 1      // 1 = 無源蜂鳴器（Wokwi 的就是），用 tone() 發聲；0 = 有源蜂鳴器，通電就響
#define BUZZER_ACTIVE_LEVEL HIGH // 只有有源蜂鳴器會用到
#define LED_ACTIVE_LEVEL HIGH

// GPS（NEO-6M）
#define GPS_RX_PIN 16        // ESP32 接收 ← GPS TX
#define GPS_TX_PIN 17        // ESP32 發送 → GPS RX
#define GPS_BAUD_RATE 9600

// =====================================================================
// 5. 跌倒偵測
// =====================================================================
#define FALL_THRESHOLD_G 2.0f           // 加速度超過這個值（g）視為疑似跌倒
#define FALL_GYRO_THRESHOLD_DPS 200.0f  // 或角速度超過這個值（度/秒）
#define FALL_STILLNESS_THRESHOLD_G 0.3f // 閾值模式：衝擊後偏離 1g 小於這個值算靜止
#define FALL_POST_IMPACT_SAMPLES 25     // 觸發後再收集 25 筆（0.5 秒）才判斷
#define FALL_STILLNESS_SAMPLES 10       // 閾值模式：用最後 10 筆判斷是否靜止
#define FALL_ALERT_REARM_MS 30000UL     // 一次跌倒處理完後，多久才再偵測下一次

// IMU 取樣：必須與 ai_model/train_fall_detection.py 的取樣率一致
#define IMU_SAMPLE_RATE_HZ 50
#define IMU_SAMPLE_INTERVAL_MS (1000 / IMU_SAMPLE_RATE_HZ) // 20 毫秒
#define GRAVITY_MS2 9.80665f

// AI 模型（有 fall_detection_model.h 才會啟用，沒有就只用閾值）
#define TFLITE_WINDOW_SIZE 50
#define TFLITE_NUM_AXES 6
#define TFLITE_INPUT_SIZE (TFLITE_WINDOW_SIZE * TFLITE_NUM_AXES) // 300
#define TFLITE_ARENA_SIZE (24 * 1024)
#define TFLITE_CONFIDENCE_THRESHOLD 0.7f

// 計步
#define STEP_THRESHOLD_G 1.2f
#define STEP_MIN_INTERVAL_MS 300

// =====================================================================
// 6. 按鈕與警報
// =====================================================================
#define BUTTON_DEBOUNCE_MS 30
#define SOS_LONG_PRESS_MS 2000          // 長按 2 秒發出求救
#define FALL_CANCEL_WINDOW_MS 10000     // 偵測到跌倒後倒數 10 秒，期間按一下可取消
#define FALL_CANCEL_GRACE_MS 5000       // 取消後 5 秒內不再偵測（避免起身的動作又觸發）
#define ALARM_AUTO_STOP_MS 60000UL      // 警報響 60 秒後自動停止（按一下也可停止）
// 警報叫聲：高低音交替（頻率只對無源蜂鳴器有作用，有源蜂鳴器會持續響）
#define BUZZER_HIGH_HZ 2500
#define BUZZER_LOW_HZ 2000              // 開機的嗶聲也用這個
#define BUZZER_SWITCH_MS 250            // 每 250 毫秒換一次音

// =====================================================================
// 7. 健康監測（MAX30102）
// =====================================================================
#define HEART_RATE_MIN 50
#define HEART_RATE_MAX 120
#define SPO2_ALERT_THRESHOLD 90
#define HEALTH_FINGER_IR_THRESHOLD 50000 // 紅外線值低於這個值視為沒放手指
#define HEALTH_DATA_STALE_MS 10000
#define HEALTH_SAMPLE_PERIOD_MS 40       // 100 Hz ÷ 4 次平均 = 25 Hz

// =====================================================================
// 8. 電子圍欄（GPS）
// =====================================================================
// 平常用 App 設定的圍欄（每分鐘從 Firebase 下載）；還沒下載到之前用這個
#define GEOFENCE_CENTER_LAT 25.0330
#define GEOFENCE_CENTER_LNG 121.5654
#define GEOFENCE_RADIUS_M 500.0
#define EARTH_RADIUS_M 6371000.0
#define GEOFENCE_FETCH_INTERVAL_MS 60000UL
#define GPS_MAX_FIX_AGE_MS 5000          // 定位超過這個時間沒更新就視為無效

// =====================================================================
// 9. 排程
// =====================================================================
#define LOOP_INTERVAL_MS 1000            // 主迴圈的慢速工作每秒做一次
#define GPS_UPDATE_INTERVAL_MS 5000
#define HEALTH_UPDATE_INTERVAL_MS 3000
#define FIREBASE_SYNC_INTERVAL_MS 10000
#define LIVE_MOTION_INTERVAL_MS 2000     // 即時加速度多久上傳一次
#define LIVE_MOTION_BUFFER 250           // 保留最近 250 筆（5 秒），網路稍慢也不會漏
#define CONTROL_FETCH_INTERVAL_MS 3000   // 多久檢查一次網頁上的 AI 開關
#define NET_RETRY_INTERVAL_MS 10000      // 上面兩項失敗後多久再試

// 感測器任務（FreeRTOS）
#define SENSOR_TASK_STACK 8192           // TFLite 推論需要比較大的堆疊
#define SENSOR_TASK_PRIORITY 2           // 比 loop()（優先權 1）高

#endif // CONFIG_H
