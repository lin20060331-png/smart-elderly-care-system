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
#define WIFI_RECONNECT_INTERVAL_MS 10000 // 重連間隔（毫秒，非阻塞，給連線足夠時間完成）

// ==================== Firebase 設定 ====================
#define FIREBASE_HOST "your-project.firebaseio.com"
#define FIREBASE_AUTH "YOUR_FIREBASE_DATABASE_SECRET"
#define FIREBASE_PATH "/users/" USER_ID

// ==================== LINE Messaging API 設定 ====================
// 舊版 LINE 權杖通知服務已於 2025-03-31 終止，本系統使用 LINE Messaging API 的 push 訊息
// Channel Access Token 請至 LINE Developers Console 的 Messaging API 頻道取得
#define LINE_CHANNEL_ACCESS_TOKEN "YOUR_LINE_CHANNEL_ACCESS_TOKEN"
#define LINE_TARGET_ID "YOUR_LINE_USER_OR_GROUP_ID" // 接收者 userId / groupId
#define LINE_PUSH_URL "https://api.line.me/v2/bot/message/push"
#define LINE_HTTP_TIMEOUT_MS 5000               // HTTPS 請求逾時（毫秒）
#define ALERT_THROTTLE_MS 300000UL              // 同類型警報最短間隔（5 分鐘）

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
#define FALL_POST_IMPACT_SAMPLES 25     // 閾值觸發後再收集的樣本數（25 筆 = 0.5 秒 @50Hz）
#define FALL_STILLNESS_SAMPLES 10       // 閾值模式：以最後 N 筆樣本判斷是否靜止
#define FALL_ALERT_REARM_MS 30000UL     // 跌倒警報發出後，重新啟用偵測的時間（毫秒）

// ==================== IMU 取樣設定 ====================
// 必須與 ai_model/train_fall_detection.py 的訓練取樣率一致（50 Hz）
#define IMU_SAMPLE_RATE_HZ 50
#define IMU_SAMPLE_INTERVAL_MS (1000 / IMU_SAMPLE_RATE_HZ) // 20 毫秒
#define GRAVITY_MS2 9.80665f            // 1g = 9.80665 m/s²（模型輸入使用 m/s²）

// ==================== AI 模型設定 ====================
// 模型輸入：50 個時間步 × 6 軸（ax,ay,az 單位 m/s²；gx,gy,gz 單位 度/秒）
// 已依訓練時的 StandardScaler（Z-score）標準化，展平為 300 個 float32
#define TFLITE_WINDOW_SIZE 50           // 時間窗口樣本數（與訓練 WINDOW_SIZE 一致）
#define TFLITE_NUM_AXES 6               // 每個樣本的軸數（與訓練 NUM_AXES 一致）
#define TFLITE_INPUT_SIZE (TFLITE_WINDOW_SIZE * TFLITE_NUM_AXES) // 300 個輸入特徵
#define TFLITE_ARENA_SIZE (24 * 1024)   // TFLite 張量記憶體（bytes），float32 模型足夠
#define TFLITE_CONFIDENCE_THRESHOLD 0.7f // AI 確認跌倒的信心門檻

// ==================== 健康監測閾值 ====================
// 與 Cloud Functions、App 統一：心率正常 50–120 bpm，血氧 < 90% 警報
#define HEART_RATE_MIN 50               // 最低正常心率
#define HEART_RATE_MAX 120              // 最高正常心率
#define SPO2_ALERT_THRESHOLD 90         // 血氧警戒值（%）
#define HEALTH_FINGER_IR_THRESHOLD 50000 // 紅外線值低於此值視為未配戴/未放手指
#define HEALTH_DATA_STALE_MS 10000      // 超過此時間沒有新心跳/血氧結果即視為無效（毫秒）

// ==================== 電子圍欄設定 ====================
#define GEOFENCE_CENTER_LAT 25.0330     // 圍欄中心緯度（預設：台北）
#define GEOFENCE_CENTER_LNG 121.5654    // 圍欄中心經度
#define GEOFENCE_RADIUS_M 500.0         // 圍欄半徑（公尺）
#define EARTH_RADIUS_M 6371000.0        // 地球半徑（公尺）

// ==================== 系統時間間隔 ====================
#define LOOP_INTERVAL_MS 1000           // 主迴圈（慢速任務）間隔（毫秒）
#define GPS_UPDATE_INTERVAL_MS 5000     // GPS 更新間隔
#define GPS_MAX_FIX_AGE_MS 5000         // GPS 定位資料超過此時間未更新即視為無效
#define HEALTH_UPDATE_INTERVAL_MS 3000  // 健康數據結果檢查間隔（感測器本身每次迴圈持續輪詢）
#define FIREBASE_SYNC_INTERVAL_MS 10000 // Firebase 同步間隔
#define NTP_SERVER "pool.ntp.org"       // NTP 時間伺服器
#define NTP_GMT_OFFSET_SEC 28800        // 時區偏移（UTC+8，秒）；GPS 的 UTC 時間也會套用此偏移
#define NTP_DAYLIGHT_OFFSET_SEC 0       // 日光節約時間偏移
#define NTP_VALID_EPOCH_SEC 1700000000UL // 系統時間大於此值（2023-11）才視為已同步

// ==================== 計步器設定 ====================
#define STEP_THRESHOLD_G 1.2f           // 步伐偵測加速度閾值
#define STEP_MIN_INTERVAL_MS 300        // 兩步之間最短間隔（毫秒）

#endif // CONFIG_H
