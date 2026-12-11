/*
 * config.h - 系統配置檔案
 * 智慧長照系統 - ESP32
 *
 * 包含所有硬體引腳定義、網路設定、感測器閾值等常數
 */

#ifndef CONFIG_H
#define CONFIG_H

// ==================== 使用者資訊 ====================
#define USER_ID "U001"

// ==================== WiFi 設定 ====================
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#define WIFI_CONNECT_TIMEOUT_MS 15000   // WiFi 連線逾時（毫秒）
#define WIFI_RECONNECT_INTERVAL_MS 5000 // 重連間隔（毫秒）

// ==================== Firebase 設定 ====================
#define FIREBASE_HOST "your-project.firebaseio.com"
#define FIREBASE_AUTH "YOUR_FIREBASE_DATABASE_SECRET"
#define FIREBASE_PATH "/users/" USER_ID

// ==================== LINE Notify 設定 ====================
#define LINE_NOTIFY_TOKEN "YOUR_LINE_NOTIFY_TOKEN"
#define LINE_NOTIFY_HOST "notify-api.line.me"
#define LINE_NOTIFY_PATH "/api/notify"

// ==================== GPS 模組引腳（NEO-6M） ====================
#define GPS_RX_PIN 16  // ESP32 接收 ← GPS TX
#define GPS_TX_PIN 17  // ESP32 發送 → GPS RX
#define GPS_BAUD_RATE 9600

// ==================== MPU6050 設定 ====================
#define MPU6050_ADDR 0x68
#define MPU6050_SDA_PIN 21
#define MPU6050_SCL_PIN 22

// ==================== MAX30102 設定 ====================
// MAX30102 使用與 MPU6050 相同的 I2C 匯流排（SDA=21, SCL=22）

// ==================== 跌倒偵測閾值 ====================
#define FALL_THRESHOLD_G 2.5f           // 加速度閾值（g），超過視為疑似跌倒
#define FALL_GYRO_THRESHOLD_DPS 300.0f  // 角速度閾值（度/秒）
#define FALL_CONFIRM_WINDOW_MS 2000     // 跌倒確認時間窗口（毫秒）
#define FALL_STILLNESS_THRESHOLD_G 0.3f // 靜止判定閾值（跌倒後不動）

// ==================== AI 模型設定 ====================
#define TFLITE_ARENA_SIZE 8192          // TFLite 記憶體配置大小（bytes）
#define TFLITE_INPUT_SIZE 6             // 輸入特徵數（ax,ay,az,gx,gy,gz）
#define TFLITE_CONFIDENCE_THRESHOLD 0.7f // AI 確認跌倒的信心門檻

// ==================== 健康監測閾值 ====================
#define HEART_RATE_MIN 40               // 最低正常心率
#define HEART_RATE_MAX 180              // 最高正常心率
#define SPO2_ALERT_THRESHOLD 90         // 血氧警戒值（%）
#define HEALTH_SAMPLE_INTERVAL_MS 100   // 取樣間隔（毫秒）
#define HEALTH_READ_TIMEOUT_MS 10000    // 讀取超時（毫秒）

// ==================== 電子圍欄設定 ====================
#define GEOFENCE_CENTER_LAT 25.0330     // 圍欄中心緯度（預設：台北）
#define GEOFENCE_CENTER_LNG 121.5654    // 圍欄中心經度
#define GEOFENCE_RADIUS_M 500.0         // 圍欄半徑（公尺）
#define EARTH_RADIUS_M 6371000.0        // 地球半徑（公尺）

// ==================== 系統時間間隔 ====================
#define LOOP_INTERVAL_MS 1000           // 主迴圈間隔（毫秒）
#define GPS_UPDATE_INTERVAL_MS 5000     // GPS 更新間隔
#define HEALTH_UPDATE_INTERVAL_MS 3000  // 健康數據更新間隔
#define FIREBASE_SYNC_INTERVAL_MS 10000 // Firebase 同步間隔
#define NTP_SERVER "pool.ntp.org"       // NTP 時間伺服器
#define NTP_GMT_OFFSET_SEC 28800        // 時區偏移（UTC+8，秒）
#define NTP_DAYLIGHT_OFFSET_SEC 0       // 日光節約時間偏移

// ==================== 計步器設定 ====================
#define STEP_THRESHOLD_G 1.2f           // 步伐偵測加速度閾值
#define STEP_MIN_INTERVAL_MS 300        // 兩步之間最短間隔（毫秒）

#endif // CONFIG_H
