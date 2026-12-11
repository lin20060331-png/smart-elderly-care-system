# 智慧照護系統 - 專案架構文件

> 版本：1.0.0 | 最後更新：2026-05-24

---

## 目錄

1. [專案總覽](#1-專案總覽)
2. [系統架構圖](#2-系統架構圖)
3. [目錄結構](#3-目錄結構)
4. [ESP32 硬體端架構](#4-esp32-硬體端架構)
5. [Flutter APP 架構](#5-flutter-app-架構)
6. [Firebase 後端架構](#6-firebase-後端架構)
7. [AI 跌倒偵測模型架構](#7-ai-跌倒偵測模型架構)
8. [資料流程](#8-資料流程)
9. [模組間通訊](#9-模組間通訊)
10. [技術棧總覽](#10-技術棧總覽)

---

## 1. 專案總覽

### 1.1 專案名稱

**智慧長者照護系統**（Smart Elderly Care System）

### 1.2 專案目標

本系統旨在透過物聯網（IoT）技術與人工智慧（AI），為長者提供全方位的即時照護方案。系統整合穿戴式硬體裝置、雲端後台與行動應用程式，實現以下核心目標：

- **即時定位追蹤**：透過 GPS 模組持續追蹤長者位置，照護者可隨時查看
- **跌倒偵測與警報**：結合 MPU6050 感測器閾值判斷與 TensorFlow Lite AI 模型，兩階段偵測跌倒事件
- **健康數據監測**：透過 MAX30102 感測器即時量測心率與血氧飽和度，異常時自動警報
- **電子圍欄**：設定安全活動範圍，長者越界時自動通知照護者
- **用藥提醒**：定時推播用藥通知，確保長者按時服藥
- **緊急通知**：透過 LINE Notify 與 Firebase Cloud Messaging (FCM) 將警報即時推送給照護者

### 1.3 系統組成

| 組件 | 技術 | 角色 |
|------|------|------|
| 硬體端 | ESP32 + Arduino | 感測器資料採集、邊緣 AI 推論、資料上傳 |
| 行動端 | Flutter (Dart) | 照護者介面、即時監控、圍欄管理、警報歷史 |
| 雲端後台 | Firebase (RTDB + Firestore + Cloud Functions) | 資料儲存、事件觸發、推播通知 |
| AI 模型 | TensorFlow / TFLite | 跌倒偵測模型訓練、量化、嵌入式部署 |
| 通知管道 | LINE Notify + FCM | 緊急警報推送 |

## 2. 系統架構圖

### 2.1 整體系統架構

```
+------------------------------------------------------------------+
|                        智慧長者照護系統                             |
+------------------------------------------------------------------+

  [硬體感測層]              [雲端服務層]              [應用展示層]
  ESP32 穿戴裝置            Firebase                  Flutter APP
+-------------------+    +---------------------+    +------------------+
|                   |    |                     |    |                  |
| +------+ +------+|    | Realtime Database   |    | HomeScreen       |
| |NEO-6M| |MPU   ||    |   /users/{uid}/     |    |  健康概覽         |
| |GPS   | |6050  ||    |     location        |    |  SOS 按鈕        |
| +------+ +------+|    |     healthData      |    |                  |
|                   |--->|     fallEvents      |--->| MapScreen        |
| +------+ +------+|    |     medications     |    |  即時定位         |
| |MAX   | |WiFi  ||    |     geofence        |    |  軌跡歷史         |
| |30102 | |模組  ||    |                     |    |                  |
| +------+ +------+|    | Cloud Functions     |    | HealthScreen     |
|                   |    |   onLocationUpdate  |    |  心率/血氧圖表    |
| +---------------+ |    |   onFallDetected    |    |                  |
| | TFLite AI     | |    |   onHealthDataUpdate|    | ReminderScreen   |
| | 跌倒偵測模型   | |    |   scheduledMedica.. |    |  用藥管理         |
| +---------------+ |    |                     |    |                  |
+-------------------+    | Firestore           |    | GeofenceScreen   |
                         |   alerts            |    |  圍欄設定         |
                         |   health_records    |    |                  |
                         |   locations         |    | AlertHistory     |
                         |   geofences         |    |  警報紀錄         |
                         |   reminders         |    |                  |
                         +---------------------+    +------------------+
                                  |
                                  |  FCM 推播
                                  v
                         +---------------------+
                         |   通知管道            |
                         |                     |
                         | +-------+ +-------+ |
                         | | LINE  | | FCM   | |
                         | |Notify | | 推播  | |
                         | +-------+ +-------+ |
                         +---------------------+
```

### 2.2 資料流向

```
 ESP32 裝置                  Firebase                     Flutter APP
+-----------+           +----------------+            +-----------+
| 感測器讀取 |--JSON-->  | Realtime DB    |--Stream--> | 即時監控   |
|           |           |   寫入資料      |            |           |
| GPS       |           +-------+--------+            | 地圖顯示   |
| MPU6050   |                   |                     | 健康圖表   |
| MAX30102  |                   v                     |           |
+-----------+           +----------------+            +-----------+
      |                 | Cloud Functions|                  ^
      |                 |   觸發判斷      |                  |
      |                 +-------+--------+            +-----------+
      |                         |                     | Firestore  |
      |                         v                     | 讀取/監聽   |
      |                 +----------------+            +-----------+
      +--LINE Notify--> | 推播通知        |--FCM---->  | 本地通知   |
        (ESP32 直送)     | 給照護者        |            | 彈出警報   |
                        +----------------+            +-----------+
```

## 3. 目錄結構

```
output/
|
|-- esp32/                              # ESP32 硬體端程式碼
|   +-- smart_care_system/
|       |-- smart_care_system.ino       # 主程式：初始化與主迴圈
|       |-- config.h                    # 全域設定：引腳、閾值、網路參數
|       |-- gps_module.h / .cpp         # GPS 定位模組（NEO-6M / TinyGPS++）
|       |-- fall_detection.h / .cpp     # 跌倒偵測模組（MPU6050 + TFLite AI）
|       |-- health_monitor.h / .cpp     # 健康監測模組（MAX30102 心率/血氧）
|       |-- wifi_manager.h / .cpp       # WiFi 連線管理與 NTP 時間同步
|       |-- firebase_sync.h / .cpp      # Firebase Realtime DB 資料同步
|       |-- notification.h / .cpp       # LINE Notify 推播通知
|       +-- geofence.h / .cpp           # 電子圍欄越界偵測（Haversine）
|
|-- flutter_app/                        # Flutter 行動端應用程式
|   |-- pubspec.yaml                    # 套件依賴與專案設定
|   +-- lib/
|       |-- main.dart                   # 應用入口：Firebase 初始化、路由、主題
|       |-- config/
|       |   +-- app_config.dart         # 全域常數：API Key、閾值、色彩
|       |-- models/
|       |   +-- user_data.dart          # 資料模型：UserData, HealthData,
|       |                               #   LocationData, GeofenceData,
|       |                               #   Reminder, AlertRecord
|       |-- services/
|       |   |-- firebase_service.dart   # Firestore CRUD 與即時監聽
|       |   |-- location_service.dart   # GPS 定位追蹤與圍欄越界檢測
|       |   +-- notification_service.dart # 本地通知與 FCM 推播處理
|       |-- screens/
|       |   |-- home_screen.dart        # 主儀表盤：健康概覽、SOS、快捷入口
|       |   |-- map_screen.dart         # 即時地圖定位與軌跡
|       |   |-- health_screen.dart      # 健康數據詳情與圖表
|       |   |-- reminder_screen.dart    # 用藥提醒管理
|       |   |-- alert_history_screen.dart # 警報歷史紀錄
|       |   |-- geofence_screen.dart    # 電子圍欄設定
|       |   +-- settings_screen.dart    # 應用設定
|       +-- widgets/
|           |-- health_card.dart        # 健康數據卡片元件
|           +-- alert_tile.dart         # 警報列表項元件
|
|-- firebase/                           # Firebase 後端配置
|   |-- cloud_functions/
|   |   +-- index.js                    # Cloud Functions：事件觸發邏輯
|   |-- database_structure.json         # Realtime Database 結構範例
|   |-- firebase_rules.json            # Realtime Database 安全規則
|   +-- firestore_rules.txt            # Firestore 安全規則
|
+-- ai_model/                           # AI 跌倒偵測模型
    |-- train_fall_detection.py         # 模型訓練腳本（資料生成 + 訓練 + 轉換）
    |-- convert_to_header.py           # TFLite 轉 C 標頭檔工具
    |-- requirements.txt               # Python 依賴套件
    +-- README.md                       # AI 模型說明文件
```

## 4. ESP32 硬體端架構

### 4.1 模組總覽

| 模組檔案 | 職責 | 核心硬體/函式庫 |
|----------|------|-----------------|
| `config.h` | 全域常數定義 | -- |
| `gps_module.h/.cpp` | GPS 定位資料採集與解析 | NEO-6M / TinyGPS++ |
| `fall_detection.h/.cpp` | 跌倒偵測（閾值 + AI 兩階段） | MPU6050 / TFLite_ESP32 |
| `health_monitor.h/.cpp` | 心率與血氧量測 | MAX30102 / SparkFun MAX3010x |
| `wifi_manager.h/.cpp` | WiFi 連線管理與 NTP 時間同步 | WiFi.h / configTime |
| `firebase_sync.h/.cpp` | 資料上傳至 Firebase RTDB | Firebase ESP32 Client |
| `notification.h/.cpp` | LINE Notify 推播通知 | WiFiClientSecure / HTTPS |
| `geofence.h/.cpp` | 電子圍欄越界偵測 | Haversine 公式 |

### 4.2 引腳配置

```
+---------------------------+
|        ESP32 DevKit       |
|                           |
|  GPIO16 (RX2) <--- GPS TX (NEO-6M)
|  GPIO17 (TX2) ---> GPS RX (NEO-6M)
|                           |
|  GPIO21 (SDA) <---> MPU6050 SDA  (I2C, 位址 0x68)
|  GPIO22 (SCL) <---> MPU6050 SCL
|                           |
|  GPIO21 (SDA) <---> MAX30102 SDA (共用 I2C 匯流排)
|  GPIO22 (SCL) <---> MAX30102 SCL
|                           |
|  內建 WiFi     <---> WiFi AP
+---------------------------+
```

| 引腳 | 功能 | 連接裝置 | 定義位置 |
|------|------|----------|----------|
| GPIO16 | UART2 RX | NEO-6M TX | `config.h` `GPS_RX_PIN` |
| GPIO17 | UART2 TX | NEO-6M RX | `config.h` `GPS_TX_PIN` |
| GPIO21 | I2C SDA | MPU6050 + MAX30102 | `config.h` `MPU6050_SDA_PIN` |
| GPIO22 | I2C SCL | MPU6050 + MAX30102 | `config.h` `MPU6050_SCL_PIN` |

### 4.3 各模組詳細說明

#### 4.3.1 GPS 模組 (`gps_module.h`)

**資料結構：**

```c
struct GpsData {
  double latitude;    // 緯度
  double longitude;   // 經度
  double altitude;    // 海拔
  double speed;       // 速度（km/h）
  int satellites;     // 衛星數量
  bool isValid;       // 資料有效性
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `gpsInit()` | 初始化 UART2 序列埠，鮑率 9600 |
| `gpsUpdate()` | 持續餵入 NMEA 資料至 TinyGPS++ 解析器（需在主迴圈中高頻呼叫） |
| `gpsGetData()` | 回傳最新的 `GpsData` 結構 |
| `gpsGetTimestamp()` | 回傳 GPS 時間戳字串（格式：`yyyy-MM-dd HH:mm:ss`） |

**依賴：** TinyGPS++ 函式庫、HardwareSerial

#### 4.3.2 跌倒偵測模組 (`fall_detection.h`)

採用**兩階段偵測策略**：先以加速度/角速度閾值快速篩選，再以 TFLite AI 模型確認。

**資料結構：**

```c
struct ImuData {
  float ax, ay, az;   // 加速度（g）
  float gx, gy, gz;   // 角速度（度/秒）
};

struct FallResult {
  bool thresholdTriggered;   // 閾值是否觸發
  bool aiConfirmed;          // AI 是否確認
  bool fallDetected;         // 最終判定
  float impactMagnitude;     // 衝擊力大小（g）
  float aiConfidence;        // AI 信心度（0~1）
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `fallDetectionInit()` | 初始化 MPU6050（I2C 位址 `0x68`）並載入 TFLite 模型至記憶體 |
| `fallReadImuData(ImuData &data)` | 讀取 6 軸原始感測器數據 |
| `fallDetect()` | 執行完整的兩階段跌倒偵測，回傳 `FallResult` |
| `fallGetStepCount()` | 回傳累計步數（基於 `STEP_THRESHOLD_G = 1.2f` 的加速度閾值） |
| `fallResetStepCount()` | 重置步數計數器 |

**閾值設定（`config.h`）：**

| 常數 | 值 | 說明 |
|------|----|------|
| `FALL_THRESHOLD_G` | 2.5 | 加速度閾值（g） |
| `FALL_GYRO_THRESHOLD_DPS` | 300.0 | 角速度閾值（度/秒） |
| `FALL_CONFIRM_WINDOW_MS` | 2000 | 跌倒確認時間窗口 |
| `FALL_STILLNESS_THRESHOLD_G` | 0.3 | 跌倒後靜止判定閾值 |
| `TFLITE_CONFIDENCE_THRESHOLD` | 0.7 | AI 確認跌倒的信心門檻 |
| `TFLITE_ARENA_SIZE` | 8192 | TFLite 記憶體分配（bytes） |

#### 4.3.3 健康監測模組 (`health_monitor.h`)

**資料結構：**

```c
struct HealthData {
  int heartRate;     // 心率（bpm）
  int spO2;          // 血氧飽和度（%）
  bool isValid;      // 數據有效性
  bool isAbnormal;   // 是否異常
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `healthMonitorInit()` | 初始化 MAX30102 感測器（共用 I2C 匯流排） |
| `healthMonitorRead()` | 讀取一次心率 + 血氧數據，回傳 `HealthData` |
| `healthIsAbnormal(data)` | 判斷數據是否異常 |
| `healthGetAlertMessage(data)` | 產生異常描述文字 |

**健康閾值（`config.h`）：**

| 常數 | 值 | 說明 |
|------|----|------|
| `HEART_RATE_MIN` | 40 | 心率下限 |
| `HEART_RATE_MAX` | 180 | 心率上限 |
| `SPO2_ALERT_THRESHOLD` | 90 | 血氧警戒值（%） |
| `HEALTH_SAMPLE_INTERVAL_MS` | 100 | 取樣間隔 |

#### 4.3.4 WiFi 管理模組 (`wifi_manager.h`)

**核心函式：**

| 函式 | 說明 |
|------|------|
| `wifiInit()` | 連線至指定 SSID，逾時 `WIFI_CONNECT_TIMEOUT_MS`（15 秒） |
| `wifiIsConnected()` | 回傳 WiFi 連線狀態 |
| `wifiReconnect()` | 非阻塞式重連（間隔 `WIFI_RECONNECT_INTERVAL_MS`，5 秒） |
| `wifiEnsureConnection()` | 自動判斷是否需要重連並執行 |
| `wifiInitTime()` | 使用 NTP 伺服器 `pool.ntp.org` 同步時間（UTC+8） |
| `wifiGetFormattedTime()` | 回傳格式化本地時間字串 |

#### 4.3.5 Firebase 同步模組 (`firebase_sync.h`)

**狀態枚舉：**

```c
enum FirebaseStatus {
  FB_OK, FB_CONNECT_FAILED, FB_AUTH_FAILED, FB_SEND_FAILED, FB_TIMEOUT
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `firebaseInit()` | 使用 `FIREBASE_HOST` 和 `FIREBASE_AUTH` 初始化連線 |
| `firebaseSyncData(gps, health, steps, fallDetected, timestamp)` | 定期上傳完整感測器資料至 `/users/{USER_ID}/` |
| `firebaseSendAlert(alertType, message, gps, timestamp)` | 上傳緊急警報至 `/users/{USER_ID}/fallEvents/` 或 `/alerts/` |

#### 4.3.6 通知模組 (`notification.h`)

透過 HTTPS 直接呼叫 LINE Notify API（`notify-api.line.me`）。

**狀態枚舉：**

```c
enum NotifyResult {
  NOTIFY_OK, NOTIFY_CONNECT_FAILED, NOTIFY_SEND_FAILED,
  NOTIFY_RATE_LIMITED, NOTIFY_AUTH_FAILED
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `notificationInit()` | 初始化通知模組 |
| `notifySendFallAlert(gps, timestamp)` | 發送跌倒警報（含 GPS 座標） |
| `notifySendHealthAlert(message, gps, timestamp)` | 發送健康異常警報 |
| `notifySendGeofenceAlert(gps, timestamp)` | 發送圍欄越界警報 |
| `notifySendMessage(message)` | 發送自訂訊息 |

#### 4.3.7 電子圍欄模組 (`geofence.h`)

使用 **Haversine 公式**計算球面兩點距離，判斷是否超出預設半徑。

**狀態枚舉：**

```c
enum GeofenceStatus {
  GEO_INSIDE,       // 在圍欄內
  GEO_OUTSIDE,      // 超出圍欄
  GEO_GPS_INVALID   // GPS 無效
};
```

**核心函式：**

| 函式 | 說明 |
|------|------|
| `geofenceInit()` | 以 `config.h` 預設值初始化（中心 25.0330, 121.5654，半徑 500m） |
| `geofenceSetCenter(lat, lng, radius)` | 動態設定圍欄中心與半徑 |
| `geofenceCheck(gps)` | 判斷 GPS 座標是否在圍欄內 |
| `geofenceCalcDistance(lat1, lng1, lat2, lng2)` | Haversine 距離計算 |
| `geofenceGetDistanceFromCenter(gps)` | 取得目前距中心距離 |

### 4.4 模組互動關係

```
                    +------------------+
                    | smart_care_      |
                    | system.ino       |
                    | (主程式/協調器)    |
                    +--------+---------+
                             |
            +-----+-----+---+---+-----+-----+-----+
            |     |     |       |     |     |     |
            v     v     v       v     v     v     v
         +----+ +----+ +----+ +----+ +----+ +----+ +----+
         |GPS | |Fall| |Hlth| |WiFi| |Fire| |Noti| |Geo |
         |Mod | |Det | |Mon | |Mgr | |base| |fy  | |fen |
         +----+ +----+ +----+ +----+ +----+ +----+ +----+
           |      |       |      |      ^      ^      |
           |      |       |      +------+      |      |
           |      +-------+------- 資料 -------+      |
           +------------------ GPS 座標 -------->------+
```

- `smart_care_system.ino` 作為協調器，依序呼叫各模組
- `fall_detection` 和 `health_monitor` 的異常結果會觸發 `notification` 和 `firebase_sync`
- `geofence` 依賴 `gps_module` 的座標資料
- `firebase_sync` 依賴 `wifi_manager` 的連線狀態
- 所有模組共用 `config.h` 的常數定義

### 4.5 主迴圈工作流程

`loop()` 函式以 `LOOP_INTERVAL_MS`（1000 毫秒）為基本週期運行，各子系統有獨立的更新間隔：

```
loop() 每 1 秒執行一次
|
|-- 1. wifiEnsureConnection()           [每次迴圈]
|       確保 WiFi 持續連線
|
|-- 2. handleGpsUpdate()                [每 5 秒，GPS_UPDATE_INTERVAL_MS]
|       呼叫 gpsUpdate() + gpsGetData()
|       更新 currentGps 全域變數
|
|-- 3. handleFallDetection()            [每次迴圈，需即時性]
|       呼叫 fallDetect()
|       若偵測到跌倒且尚未警報：
|         -> notifySendFallAlert()      發送 LINE 通知
|         -> firebaseSendAlert("fall")  上傳警報到 Firebase
|       30 秒後重置 fallAlertSent 標記
|
|-- 4. handleHealthMonitor()            [每 3 秒，HEALTH_UPDATE_INTERVAL_MS]
|       呼叫 healthMonitorRead()
|       若 isAbnormal == true：
|         -> notifySendHealthAlert()    發送 LINE 通知
|         -> firebaseSendAlert("health") 上傳警報
|
|-- 5. handleGeofenceCheck()            [每次迴圈，僅 GPS 有效時]
|       呼叫 geofenceCheck(currentGps)
|       狀態從 INSIDE 變為 OUTSIDE 時觸發：
|         -> notifySendGeofenceAlert()  發送 LINE 通知
|         -> firebaseSendAlert("geofence") 上傳警報
|
|-- 6. handleFirebaseSync()             [每 10 秒，FIREBASE_SYNC_INTERVAL_MS]
|       呼叫 firebaseSyncData() 上傳：
|         GPS, 健康數據, 步數, 跌倒狀態, 時間戳
|
+-- gpsUpdate()                         [每次迴圈尾端]
        持續餵入 GPS 序列資料
```

## 5. Flutter APP 架構

### 5.1 分層架構

```
+-------------------------------------------------------+
|                    Screens (UI 層)                      |
|  HomeScreen | MapScreen | HealthScreen | ReminderScreen |
|  AlertHistoryScreen | GeofenceScreen | SettingsScreen   |
+-------------------------------------------------------+
                          |
                          v
+-------------------------------------------------------+
|                   Services (服務層)                      |
|  FirebaseService | LocationService | NotificationService|
+-------------------------------------------------------+
                          |
                          v
+-------------------------------------------------------+
|                    Models (資料層)                       |
|  UserData | HealthData | LocationData | GeofenceData    |
|  Reminder | AlertRecord                                 |
+-------------------------------------------------------+
                          |
                          v
+-------------------------------------------------------+
|                  Config (設定層)                         |
|  AppConfig（常數、閾值、色彩、API Key）                   |
+-------------------------------------------------------+
```

### 5.2 路由配置

定義於 `main.dart` 的 `MaterialApp.routes`：

| 路由路徑 | 頁面類別 | 說明 |
|----------|----------|------|
| `/` | `HomeScreen` | 主儀表盤（預設首頁） |
| `/map` | `MapScreen` | 即時地圖定位與軌跡 |
| `/health` | `HealthScreen` | 健康數據詳情與歷史圖表 |
| `/reminders` | `ReminderScreen` | 用藥提醒管理 |
| `/alerts` | `AlertHistoryScreen` | 警報歷史紀錄 |
| `/geofence` | `GeofenceScreen` | 電子圍欄設定與管理 |
| `/settings` | `SettingsScreen` | 應用設定 |

導航方式：`Navigator.pushNamed(context, '/路徑')`

### 5.3 各頁面說明

#### HomeScreen（主儀表盤）

檔案：`lib/screens/home_screen.dart`

- **繼承**：`StatefulWidget`，使用 `_HomeScreenState` 管理狀態
- **即時監聽**：透過 `FirebaseService().streamLatestHealthData()` 和 `streamUnreadAlertCount()` 建立 Firestore 即時串流
- **主要區塊**：
  - 問候語（依時段變化：`_getGreeting()`）
  - SOS 緊急求助按鈕（`_buildSosButton()`），觸發時建立 `AlertRecord` 寫入 Firestore
  - 健康數據網格（`_buildHealthGrid()`）：心率、血氧、步數、睡眠，使用 `HealthCard` 元件
  - 快捷功能入口（`_buildQuickActions()`）：實時定位、安全圍欄、用藥提醒、警報歷史
  - 今日提醒列表（`_buildTodayReminders()`）：即時串流 `Reminder` 資料

#### 其他頁面

| 頁面 | 核心功能 |
|------|----------|
| `MapScreen` | Google Maps 顯示長者即時位置，歷史軌跡回放 |
| `HealthScreen` | 心率/血氧趨勢圖表，歷史數據查詢 |
| `ReminderScreen` | 用藥提醒的新增、編輯、刪除、完成標記 |
| `AlertHistoryScreen` | 警報紀錄列表，支援已讀/已解決標記 |
| `GeofenceScreen` | 圍欄新增、編輯、刪除、啟用/停用 |
| `SettingsScreen` | 使用者資訊管理、通知偏好設定 |

### 5.4 服務層詳解

#### FirebaseService（`lib/services/firebase_service.dart`）

**設計模式**：單例模式（`static final _instance`）

**功能矩陣**：

| 資料類型 | 寫入 | 讀取 | 即時串流 | 刪除 |
|----------|------|------|----------|------|
| UserData | `saveUser()` | `getUser()` | -- | -- |
| HealthData | `saveHealthData()` | `getHealthHistory()` | `streamLatestHealthData()` | -- |
| LocationData | `saveLocation()` | `getLocationHistory()` | `streamLatestLocation()` | -- |
| GeofenceData | `saveGeofence()` | -- | `streamGeofences()` | `deleteGeofence()` |
| Reminder | `saveReminder()` | -- | `streamReminders()` | `deleteReminder()` |
| AlertRecord | `createAlert()` | -- | `streamAlerts()` | -- |

**特殊方法**：
- `toggleGeofence(geofenceId, isActive)` -- 切換圍欄啟用狀態
- `completeReminder(reminderId)` -- 標記提醒完成
- `markAlertRead(alertId)` / `resolveAlert(alertId)` -- 更新警報狀態
- `streamUnreadAlertCount(userId)` -- 即時監聽未讀警報數（用於首頁角標）

#### LocationService（`lib/services/location_service.dart`）

**設計模式**：單例模式

**核心流程**：

```
initialize(userId)
    |-- 檢查定位權限 (Geolocator)
    |-- 載入使用者的活動圍欄 (_loadGeofences)
    +-- 回傳初始化結果

startTracking()
    |-- 建立 Geolocator.getPositionStream()
    |-- 每次位置更新：
    |     |-- _onNewPosition()
    |     |     |-- 建立 LocationData 物件
    |     |     |-- firebaseService.saveLocation()  寫入 Firestore
    |     |     +-- _checkGeofenceBreach()          圍欄檢查
    |     +-- _checkGeofenceBreach()
    |           |-- 遍歷 _activeGeofences
    |           |-- _calculateDistance() (Haversine)
    |           +-- 若越界：_triggerGeofenceAlert()
    |                 |-- firebaseService.createAlert()
    |                 +-- notificationService.showAlertNotification()
```

**距離計算**：使用 `_calculateDistance()` 實作 Haversine 公式，地球半徑常數 `6371000` 公尺。

#### NotificationService（`lib/services/notification_service.dart`）

**設計模式**：單例模式

**通知管道（Android Channel）**：

| 常數名稱 | Channel ID | 用途 | 優先級 |
|----------|------------|------|--------|
| `NOTIFICATION_CHANNEL_ALERT` | `alert_channel` | 跌倒/SOS/越界等緊急通知 | MAX（全螢幕提示） |
| `NOTIFICATION_CHANNEL_REMINDER` | `reminder_channel` | 用藥與日程提醒 | HIGH |
| `NOTIFICATION_CHANNEL_HEALTH` | `health_channel` | 健康數據異常 | HIGH |

**公開方法**：

| 方法 | 說明 |
|------|------|
| `initialize()` | 初始化本地通知、建立 Channel、請求 FCM 權限、設定訊息處理 |
| `showAlertNotification(title, body)` | 發送緊急警報（`fullScreenIntent: true`） |
| `showReminderNotification(id, title, body)` | 發送用藥提醒 |
| `showHealthNotification(title, body)` | 發送健康異常通知 |
| `cancelNotification(id)` / `cancelAllNotifications()` | 取消通知 |

**FCM 整合**：
- 前台收到推播時，透過 `FirebaseMessaging.onMessage` 監聽並轉為本地通知
- 背景點擊通知透過 `FirebaseMessaging.onMessageOpenedApp` 處理導航

### 5.5 資料模型

定義於 `lib/models/user_data.dart`，所有模型均實作 `fromFirestore()` 工廠建構函式與 `toFirestore()` 序列化方法。

| 模型類別 | 主要欄位 | 特殊方法 |
|----------|----------|----------|
| `UserData` | uid, name, age, phone, emergencyContact, emergencyPhone, avatarUrl | -- |
| `HealthData` | heartRate, spO2, steps, sleepHours, temperature | `isHeartRateAbnormal`（getter，< 60 或 > 100）、`isSpO2Abnormal`（< 95） |
| `LocationData` | latitude, longitude, accuracy, speed, timestamp | -- |
| `GeofenceData` | name, centerLatitude, centerLongitude, radiusMeters, isActive | `copyWith()` |
| `Reminder` | title, description, type（enum: medication/schedule/checkup/other）, scheduledTime, isRecurring, recurringPattern, isCompleted | `copyWith()` |
| `AlertRecord` | type（enum: fall/geofenceExit/abnormalHeartRate/lowSpO2/sos/other）, severity（enum: low/medium/high/critical）, title, message, latitude, longitude, isRead, isResolved | `copyWith()` |

### 5.6 狀態管理

本專案採用 **Flutter 原生狀態管理**方式：

- **`StatefulWidget` + `setState()`**：各頁面使用 `StatefulWidget`，透過 `setState()` 觸發 UI 更新
- **Firestore Stream**：透過 `StreamBuilder` 監聯 Firestore 即時串流，實現資料變更時自動更新 UI
- **單例服務**：`FirebaseService`、`LocationService`、`NotificationService` 均為單例，確保全域共享同一實例

### 5.7 主題設計

- 使用 **Material Design 3**（`useMaterial3: true`）
- 主色調：綠色（`0xFF4CAF50`）
- 支援亮色/暗色主題切換（`themeMode: ThemeMode.system`）
- 大字體設計適配老年使用者（`headlineSmall: 24px`、`bodyLarge: 16px`）

## 6. Firebase 後端架構

### 6.1 Realtime Database 結構

資料儲存於 Firebase Realtime Database，路徑結構如下（定義於 `database_structure.json`）：

```
/
|-- users/
|   +-- {userId}/                       # 例如 "U001"
|       |-- profile/                    # 使用者基本資料
|       |   |-- name: "王大明"
|       |   |-- age: 78
|       |   |-- gender: "male"
|       |   |-- emergencyContact: "+886912345678"
|       |   |-- emergencyContactName: "王小華"
|       |   |-- bloodType: "A+"
|       |   |-- medicalConditions: ["高血壓", "糖尿病"]
|       |   +-- createdAt: "2026-01-15 08:00:00"
|       |
|       |-- healthData/                 # 健康數據紀錄
|       |   +-- {recordId}/             # 例如 "rec_20260524_103000"
|       |       |-- heartRate: 78
|       |       |-- oxygen: 97
|       |       |-- steps: 3200
|       |       |-- bodyTemperature: 36.5
|       |       |-- fallDetected: false
|       |       |-- batteryLevel: 85
|       |       +-- timestamp: "2026-05-24 10:30:00"
|       |
|       |-- location/                   # 最新位置（單一節點，持續覆寫）
|       |   |-- latitude: 25.0330
|       |   |-- longitude: 121.5654
|       |   |-- altitude: 15.2
|       |   |-- accuracy: 5.0
|       |   +-- timestamp: "2026-05-24 10:30:00"
|       |
|       |-- fallEvents/                 # 跌倒事件紀錄
|       |   +-- {eventId}/
|       |       |-- timestamp, latitude, longitude
|       |       |-- severity: "high"
|       |       |-- accelerationPeak: 4.2
|       |       |-- resolved: false
|       |       +-- notificationSent: true
|       |
|       |-- medications/                # 用藥設定
|       |   +-- {medId}/
|       |       |-- name: "降血壓藥 Amlodipine"
|       |       |-- dosage: "5mg"
|       |       |-- schedule: "08:00"        # 多時段以逗號分隔
|       |       |-- frequency: "daily"
|       |       +-- active: true
|       |
|       +-- geofence/                   # 電子圍欄設定
|           |-- centerLat: 25.0330
|           |-- centerLng: 121.5654
|           |-- radiusMeters: 500
|           |-- label: "住家周邊"
|           +-- enabled: true
|
|-- caregivers/                         # 照護者資料
|   +-- {caregiverId}/
|       |-- profile/
|       |   |-- name, phone, relationship
|       |   +-- fcmToken: "dK8x..."        # FCM 推播 Token
|       +-- patients/
|           +-- {userId}: true              # 負責的被照護者
|
|-- alerts/                             # 警報紀錄
|   +-- {userId}/
|       +-- {alertId}/
|           |-- type: "fall" | "geofence_violation" | "health_anomaly"
|           |-- message, severity, timestamp
|           +-- acknowledged: false
|
+-- notifications/                      # 通知紀錄
    +-- {userId}/
        +-- {notifId}/
            |-- type: "medication_reminder" | "geofence_violation"
            |-- title, body, timestamp
            +-- read: false
```

### 6.2 Firestore 集合結構

Flutter APP 端使用 Cloud Firestore，集合名稱定義於 `AppConfig`：

| 集合常數 | 集合名稱 | 用途 |
|----------|----------|------|
| `COLLECTION_USERS` | `users` | 使用者基本資料 |
| `COLLECTION_HEALTH` | `health_records` | 健康數據歷史 |
| `COLLECTION_LOCATIONS` | `locations` | 位置紀錄 |
| `COLLECTION_GEOFENCES` | `geofences` | 圍欄配置 |
| `COLLECTION_REMINDERS` | `reminders` | 提醒排程 |
| `COLLECTION_ALERTS` | `alerts` | 警報紀錄 |

> **注意**：系統同時使用 Realtime Database（ESP32 端寫入）和 Firestore（APP 端讀寫），Cloud Functions 的 `createAlert()` 會同時寫入兩者以保持同步。

### 6.3 Cloud Functions 詳解

定義於 `firebase/cloud_functions/index.js`，共有 4 個觸發式函式和 1 個 HTTP 端點：

#### 6.3.1 onLocationUpdate -- 地理圍欄越界偵測

```
觸發條件：/users/{userId}/location 節點寫入
邏輯流程：
  1. 讀取新的 latitude/longitude
  2. 查詢 /users/{userId}/geofence 設定
  3. 以 haversineDistance() 計算距離
  4. 若距離 > radiusMeters：
     - createAlert() 寫入警報
     - notifyCaregivers() 推播通知
  5. 距離超過 2 倍半徑時，severity 升級為 HIGH
```

#### 6.3.2 onFallDetected -- 跌倒警報處理

```
觸發條件：/users/{userId}/fallEvents/{eventId} 新增節點
邏輯流程：
  1. 讀取跌倒事件資料（座標、加速度峰值）
  2. 根據 accelerationPeak > 5.0 判定 severity
  3. createAlert() 寫入警報（同時寫入 RTDB + Firestore）
  4. 讀取 /users/{userId}/profile 取得使用者姓名
  5. notifyCaregivers() 推播通知所有負責的照護者
  6. 若 severity == HIGH 且有緊急聯絡人，可擴展 SMS 通知
  7. 標記 notificationSent: true
```

#### 6.3.3 onHealthDataUpdate -- 健康異常偵測

```
觸發條件：/users/{userId}/healthData/{recordId} 新增節點
閾值設定（HEALTH_THRESHOLDS）：
  - 心率：50 ~ 120 bpm
  - 血氧：90 ~ 100 %
邏輯流程：
  1. 檢查 heartRate 和 oxygen 是否超出正常範圍
  2. 收集所有異常項目至 anomalies 陣列
  3. 若無異常則不做任何處理
  4. 判定嚴重程度：
     - 血氧 < 85 或心率 > 150 或心率 < 40 或多項異常 -> HIGH
     - 其餘 -> MEDIUM
  5. createAlert() + notifyCaregivers()
```

#### 6.3.4 scheduledMedicationReminder -- 定時用藥提醒

```
觸發條件：Cloud Scheduler，每 1 分鐘執行
時區：Asia/Taipei
邏輯流程：
  1. 取得目前時間 HH:mm 格式
  2. 遍歷所有 /users/ 節點
  3. 對每個使用者檢查 medications/
  4. 比對 med.schedule（逗號分隔多時段）是否包含目前時間
  5. 收集到期的藥物清單
  6. 寫入 /notifications/{userId}/ 通知紀錄
  7. 發送 FCM 推播給使用者裝置
  8. notifyCaregivers() 同時通知照護者
```

#### 6.3.5 manualHealthCheck -- HTTP Callable 端點

```
類型：functions.https.onCall
用途：管理後台手動觸發健康檢查
驗證：必須通過 Firebase Auth
參數：{ userId: string }
回傳：{ status, latestRecord, anomalies, checkedAt }
```

### 6.4 輔助函式

| 函式名稱 | 說明 |
|----------|------|
| `haversineDistance(lat1, lon1, lat2, lon2)` | 計算兩點球面距離（公尺） |
| `notifyCaregivers(userId, title, body, extraData)` | 查詢所有負責照護者的 FCM Token，批次發送推播（`messaging.sendEachForMulticast`） |
| `createAlert(userId, alertType, message, severity, details)` | 同時寫入 RTDB `/alerts/{userId}/` 和 Firestore `alerts` 集合 |

## 7. AI 跌倒偵測模型架構

### 7.1 模型概述

訓練腳本：`ai_model/train_fall_detection.py`

跌倒偵測模型是一個輕量級全連接神經網路，設計目標為在 ESP32 微控制器上以 TFLite 格式執行即時推論，模型大小控制在 50KB 以內。

### 7.2 輸入與輸出

| 項目 | 規格 |
|------|------|
| 輸入維度 | 300（`WINDOW_SIZE=50` 個時間樣本 x `NUM_AXES=6` 軸） |
| 6 軸數據 | ax, ay, az（加速度，m/s^2）, gx, gy, gz（角速度，度/秒） |
| 輸出維度 | 1（跌倒機率，0.0 ~ 1.0） |
| 判定門檻 | `TFLITE_CONFIDENCE_THRESHOLD = 0.7`（信心度 >= 0.7 視為跌倒） |

### 7.3 網路架構

```
Layer (type)                Output Shape      Param #
================================================================
sensor_input (Input)        (None, 300)       0
dense_1 (Dense, ReLU)       (None, 64)        19,264
bn_1 (BatchNormalization)   (None, 64)        256
dropout_1 (Dropout, 0.3)    (None, 64)        0
dense_2 (Dense, ReLU)       (None, 32)        2,080
bn_2 (BatchNormalization)   (None, 32)        128
dropout_2 (Dropout, 0.2)    (None, 32)        0
dense_3 (Dense, ReLU)       (None, 16)        528
fall_probability (Sigmoid)  (None, 1)         17
================================================================
Total params: ~22,273
```

**設計考量**：
- 使用 `Dense` 全連接層而非 CNN/LSTM，以減少運算量和記憶體占用
- `BatchNormalization` 加速收斂並穩定訓練
- `Dropout`（0.3 和 0.2）防止在合成數據上過擬合
- 逐層壓縮維度：300 -> 64 -> 32 -> 16 -> 1

### 7.4 訓練管線

```
步驟 1: 合成數據生成
    |-- generate_normal_activity()  7,000 筆正常活動
    |   |-- stationary（靜止）
    |   |-- walking（行走，週期性加速度）
    |   |-- sitting（緩慢坐下）
    |   +-- standing（站立晃動）
    |
    +-- generate_fall_data()        3,000 筆跌倒事件
        |-- 自由落體階段（az -> 0，失重）
        |-- 衝擊階段（加速度 25~60 m/s^2）
        +-- 跌倒後靜止（姿態改變：側躺/仰臥/趴下）

步驟 2: 數據切分
    |-- 訓練集 70%
    |-- 驗證集 15%
    +-- 測試集 15%（使用 stratified split 保持跌倒比例）

步驟 3: 數據預處理
    |-- StandardScaler Z-score 正規化（均值=0，標準差=1）
    +-- 儲存 scaler 參數至 scaler_params.npz（供推論使用）

步驟 4: 模型訓練
    |-- 優化器：Adam (lr=0.001)
    |-- 損失函數：binary_crossentropy
    |-- 評估指標：accuracy, AUC
    |-- Callbacks：
    |     |-- EarlyStopping（monitor=val_auc, patience=8）
    |     +-- ReduceLROnPlateau（monitor=val_loss, factor=0.5, patience=4）
    +-- 批次大小：64，最多 50 epochs

步驟 5: 模型評估
    |-- 計算混淆矩陣（TP, TN, FP, FN）
    +-- 輸出 Precision, Recall, F1 Score
```

### 7.5 超參數總覽

| 參數 | 值 | 定義位置 |
|------|----|----------|
| `WINDOW_SIZE` | 50 | 時間窗口大小 |
| `NUM_AXES` | 6 | 感測器軸數 |
| `NUM_FEATURES` | 300 | 輸入特徵數 |
| `NUM_SAMPLES` | 10,000 | 合成樣本總數 |
| `FALL_RATIO` | 0.3 | 跌倒樣本佔比 |
| `EPOCHS` | 50 | 最大訓練回合數 |
| `BATCH_SIZE` | 64 | 批次大小 |
| `LEARNING_RATE` | 0.001 | 初始學習率 |
| `SEED` | 42 | 隨機種子 |

### 7.6 部署流程

```
train_fall_detection.py
        |
        v
[1] 訓練 Keras 模型
        |  model.save() -> fall_detection_model/
        v
[2] 轉換為 TFLite（動態範圍量化，float16）
        |  tf.lite.TFLiteConverter
        |  converter.optimizations = [tf.lite.Optimize.DEFAULT]
        |  -> fall_detection.tflite
        v
[3] 驗證 TFLite 推論
        |  tf.lite.Interpreter
        |  verify_tflite_model()
        v
[4] 匯出 C 標頭檔
        |  export_c_header()
        |  -> fall_detection_model.h
        |  包含：
        |    const unsigned char fall_detection_model[]  (位元組陣列)
        |    const unsigned int fall_detection_model_len  (長度)
        v
[5] 嵌入 ESP32
        ESP32 專案 include fall_detection_model.h
        TFLite Micro 載入模型至 TFLITE_ARENA_SIZE (8192 bytes)
```

### 7.7 輸出檔案

| 檔案 | 說明 |
|------|------|
| `fall_detection_model/` | Keras SavedModel 格式 |
| `fall_detection.tflite` | TFLite 量化模型（目標 < 50KB） |
| `fall_detection_model.h` | C 標頭檔（`alignas(8) const unsigned char fall_detection_model[]`） |
| `scaler_params.npz` | StandardScaler 的 mean 和 scale 參數 |

## 8. 資料流程

### 8.1 情境一：正常健康數據上傳

```
[ESP32]                        [Firebase]                    [Flutter APP]
   |                               |                              |
   | healthMonitorRead()           |                              |
   | MAX30102 讀取心率+血氧         |                              |
   |                               |                              |
   | firebaseSyncData()            |                              |
   |---JSON PUT------------------->|                              |
   | /users/U001/healthData/       |                              |
   | {heartRate,oxygen,steps,      |                              |
   |  timestamp,fallDetected}      |                              |
   |                               |                              |
   |                               | Cloud Function 觸發           |
   |                               | onHealthDataUpdate()         |
   |                               | 檢查閾值 -> 正常，不警報       |
   |                               |                              |
   |                               | Firestore 同步               |
   |                               |--Stream 推送---------------->|
   |                               |                              |
   |                               |              streamLatestHealthData()
   |                               |              setState() 更新 UI
   |                               |              HealthCard 顯示最新數值
```

### 8.2 情境二：跌倒偵測與警報

```
[ESP32]                    [Firebase]               [Flutter APP]    [LINE]
   |                           |                         |             |
   | fallDetect()              |                         |             |
   | 階段1: 加速度>2.5g        |                         |             |
   |   thresholdTriggered=true |                         |             |
   | 階段2: TFLite AI 推論     |                         |             |
   |   aiConfidence>0.7        |                         |             |
   |   fallDetected=true       |                         |             |
   |                           |                         |             |
   | notifySendFallAlert()     |                         |             |
   |---HTTPS POST-------------------------------------------------->|
   | LINE Notify API           |                         |      照護者收到
   | 含GPS座標+時間戳           |                         |      LINE 訊息
   |                           |                         |             |
   | firebaseSendAlert("fall") |                         |             |
   |---JSON PUT--------------->|                         |             |
   | /users/U001/fallEvents/   |                         |             |
   | {timestamp,lat,lng,       |                         |             |
   |  severity,accelPeak}      |                         |             |
   |                           |                         |             |
   |                  onFallDetected() 觸發               |             |
   |                  createAlert() 寫入                  |             |
   |                  RTDB + Firestore                   |             |
   |                           |                         |             |
   |                  notifyCaregivers()                  |             |
   |                  FCM 推播  |                         |             |
   |                           |---FCM Push------------>|             |
   |                           |         showAlertNotification()      |
   |                           |         全螢幕緊急警報               |
   |                           |                         |             |
   |                           |         streamAlerts()  |             |
   |                           |---Stream 推送---------->|             |
   |                           |         AlertHistoryScreen 更新      |
```

### 8.3 情境三：電子圍欄越界

```
[ESP32]                    [Firebase]               [Flutter APP]    [LINE]
   |                           |                         |             |
   | gpsGetData()              |                         |             |
   | 取得新 GPS 座標            |                         |             |
   |                           |                         |             |
   | geofenceCheck(gps)        |                         |             |
   | Haversine 計算距離         |                         |             |
   | distance > 500m           |                         |             |
   | status = GEO_OUTSIDE      |                         |             |
   | (前一狀態為 GEO_INSIDE)    |                         |             |
   |                           |                         |             |
   | notifySendGeofenceAlert() |                         |             |
   |---HTTPS POST-------------------------------------------------->|
   | LINE Notify 越界通知       |                         |             |
   |                           |                         |             |
   | firebaseSendAlert("geofence")                       |             |
   |---JSON PUT--------------->|                         |             |
   | /users/U001/location      |                         |             |
   |                           |                         |             |
   |                  onLocationUpdate() 觸發             |             |
   |                  haversineDistance() 計算             |             |
   |                  distance > radiusMeters             |             |
   |                  createAlert() + notifyCaregivers()  |             |
   |                           |---FCM Push------------>|             |
   |                           |                         |             |
   |       同時 LocationService (APP 端)                  |             |
   |       _checkGeofenceBreach() 也會偵測                |             |
   |       _triggerGeofenceAlert()                       |             |
   |       建立 AlertRecord 寫入 Firestore               |             |
   |       showAlertNotification() 本地通知               |             |
```

### 8.4 情境四：用藥提醒

```
[Cloud Scheduler]          [Cloud Functions]         [Flutter APP]    [使用者裝置]
   |                           |                         |             |
   | 每分鐘觸發                 |                         |             |
   |-------------------------->|                         |             |
   |   scheduledMedicationReminder()                     |             |
   |                           |                         |             |
   |                  取得目前時間 HH:mm                   |             |
   |                  遍歷 /users/ 所有使用者              |             |
   |                  比對 medications.schedule           |             |
   |                  例如 "08:00" == currentTime        |             |
   |                           |                         |             |
   |                  收集到期藥物：                       |             |
   |                  "降血壓藥 5mg、降血糖藥 500mg"       |             |
   |                           |                         |             |
   |                  寫入 /notifications/{userId}/       |             |
   |                  {type:"medication_reminder",        |             |
   |                   title, body, read:false}           |             |
   |                           |                         |             |
   |                  messaging.send()                    |             |
   |                           |---FCM Push------------------------->|
   |                           |                         |   本地通知彈出 |
   |                           |                         |   "請記得服用..." |
   |                           |                         |             |
   |                  notifyCaregivers()                  |             |
   |                           |---FCM Push------------>|             |
   |                           |         showReminderNotification()   |
   |                           |         照護者收到提醒               |
```

## 9. 模組間通訊

### 9.1 ESP32 -> Firebase Realtime Database

**協定**：HTTPS REST API（透過 Firebase ESP32 Client 函式庫）

**認證**：Database Secret（`config.h` 中的 `FIREBASE_AUTH`）

**基礎路徑**：`/users/{USER_ID}/`（`USER_ID` 定義為 `"U001"`）

**定期同步資料格式**（`firebaseSyncData()` 每 10 秒上傳）：

```json
// 寫入路徑: /users/U001/healthData/{recordId}
{
  "userId": "U001",
  "timestamp": "2026-05-24 10:30:00",
  "heartRate": 78,
  "oxygen": 97,
  "steps": 3200,
  "bodyTemperature": 36.5,
  "fallDetected": false,
  "batteryLevel": 85
}

// 寫入路徑: /users/U001/location
{
  "latitude": 25.0330,
  "longitude": 121.5654,
  "altitude": 15.2,
  "accuracy": 5.0,
  "timestamp": "2026-05-24 10:30:00"
}
```

**警報資料格式**（`firebaseSendAlert()` 事件觸發時上傳）：

```json
// 寫入路徑: /users/U001/fallEvents/{eventId}
{
  "timestamp": "2026-05-24 11:00:00",
  "latitude": 25.0335,
  "longitude": 121.5660,
  "severity": "high",
  "accelerationPeak": 4.2,
  "resolved": false,
  "notificationSent": false
}
```

### 9.2 ESP32 -> LINE Notify

**協定**：HTTPS POST

**端點**：`https://notify-api.line.me/api/notify`

**認證**：Bearer Token（`config.h` 中的 `LINE_NOTIFY_TOKEN`）

**Content-Type**：`application/x-www-form-urlencoded`

**訊息格式範例**：

| 警報類型 | 訊息內容模板 |
|----------|-------------|
| 跌倒警報 | `"偵測到跌倒！衝擊力=4.20g，AI信心度=0.85\n位置: 25.0335, 121.5660\n時間: 2026-05-24 11:00:00"` |
| 健康異常 | `"健康異常：心率過高 125bpm（正常 40-180）\n位置: 25.0330, 121.5654"` |
| 圍欄越界 | `"使用者越界！距中心 650 公尺\n位置: 25.0400, 121.5700"` |

### 9.3 Cloud Functions -> FCM 推播

**使用方法**：`admin.messaging().sendEachForMulticast(message)`

**訊息結構**：

```json
{
  "notification": {
    "title": "跌倒警報",
    "body": "王大明 可能發生跌倒！位置：25.0335, 121.5660"
  },
  "data": {
    "userId": "U001",
    "timestamp": "2026-05-24T11:00:00.000Z",
    "alertType": "fall",
    "severity": "high",
    "eventId": "fall_20260524_110000",
    "latitude": "25.0335",
    "longitude": "121.5660"
  },
  "tokens": ["dK8x...caregiver_fcm_token"]
}
```

### 9.4 Flutter APP <-> Firestore

**協定**：Firestore SDK（gRPC）

**即時串流監聽路徑**：

| 串流方法 | Firestore 查詢 | 用途 |
|----------|---------------|------|
| `streamLatestHealthData(userId)` | `health_records` WHERE userId, ORDER BY recordedAt DESC, LIMIT 1 | 首頁健康卡片 |
| `streamLatestLocation(userId)` | `locations` WHERE userId, ORDER BY timestamp DESC, LIMIT 1 | 地圖定位 |
| `streamGeofences(userId)` | `geofences` WHERE userId | 圍欄清單 |
| `streamReminders(userId)` | `reminders` WHERE userId, ORDER BY scheduledTime | 提醒列表 |
| `streamAlerts(userId)` | `alerts` WHERE userId, ORDER BY createdAt DESC, LIMIT 50 | 警報歷史 |
| `streamUnreadAlertCount(userId)` | `alerts` WHERE userId AND isRead==false | 未讀角標 |

### 9.5 照護者查詢機制

Cloud Functions 透過 Realtime Database 的 `/caregivers/` 節點建立照護者與被照護者的關聯：

```
查詢流程 (notifyCaregivers):
  1. 讀取 /caregivers/ 所有照護者
  2. 檢查 caregivers[cgId].patients[userId] === true
  3. 取得 caregivers[cgId].profile.fcmToken
  4. 收集所有符合的 Token
  5. 批次發送 FCM 推播
```

## 10. 技術棧總覽

### 10.1 硬體與嵌入式

| 技術 | 版本/型號 | 用途 |
|------|----------|------|
| ESP32 | DevKit V1 | 主控制器（雙核 240MHz，WiFi + BLE） |
| Arduino Framework | -- | ESP32 開發框架 |
| NEO-6M | -- | GPS 定位模組（UART 9600bps） |
| MPU6050 | I2C 0x68 | 6 軸慣性量測單元（加速度 + 陀螺儀） |
| MAX30102 | I2C | 脈搏血氧感測器（心率 + SpO2） |
| TinyGPS++ | -- | NMEA 解析函式庫 |
| SparkFun MAX3010x | -- | MAX30102 驅動函式庫 |
| Firebase ESP32 Client | -- | Firebase RTDB 通訊 |
| ArduinoJson | -- | JSON 序列化/反序列化 |
| TensorFlowLite_ESP32 | -- | TFLite Micro 推論引擎 |

### 10.2 行動應用

| 技術 | 用途 |
|------|------|
| Flutter | 跨平台行動應用框架 |
| Dart | 程式語言 |
| Material Design 3 | UI 設計系統 |
| firebase_core | Firebase 初始化 |
| cloud_firestore | Firestore 資料存取 |
| firebase_messaging | FCM 推播通知 |
| flutter_local_notifications | 本地通知 |
| geolocator | GPS 定位與權限管理 |
| google_maps_flutter | Google Maps 地圖元件 |
| intl | 國際化與日期格式化 |
| uuid | UUID 生成（資料 ID） |

### 10.3 雲端後台

| 技術 | 用途 |
|------|------|
| Firebase Realtime Database | ESP32 端資料儲存（即時寫入/觸發） |
| Cloud Firestore | APP 端資料儲存（結構化查詢/串流） |
| Firebase Cloud Functions | 伺服器端事件處理邏輯（Node.js） |
| Firebase Cloud Messaging (FCM) | 跨平台推播通知 |
| Firebase Authentication | 使用者身份驗證 |
| Cloud Scheduler | 定時任務排程（用藥提醒） |
| Node.js | Cloud Functions 執行環境 |
| firebase-admin SDK | 伺服器端 Firebase 操作 |

### 10.4 AI / 機器學習

| 技術 | 用途 |
|------|------|
| Python 3 | 訓練腳本語言 |
| TensorFlow / Keras | 模型建構與訓練 |
| TensorFlow Lite | 模型轉換（float16 量化） |
| scikit-learn | 數據切分（train_test_split）、標準化（StandardScaler） |
| NumPy | 合成數據生成與數值運算 |

### 10.5 外部服務

| 服務 | 用途 |
|------|------|
| LINE Notify API | 緊急警報推送至照護者 LINE 帳號 |
| Google Maps API | Flutter APP 地圖顯示 |
| NTP (pool.ntp.org) | ESP32 時間同步（UTC+8） |

### 10.6 通訊協定

| 協定 | 使用場景 |
|------|----------|
| UART (9600bps) | ESP32 <-> NEO-6M GPS |
| I2C | ESP32 <-> MPU6050 + MAX30102 |
| WiFi (802.11) | ESP32 <-> 路由器 |
| HTTPS | ESP32 -> Firebase RTDB, ESP32 -> LINE Notify |
| gRPC | Flutter APP <-> Cloud Firestore |
| FCM (XMPP/HTTP) | Cloud Functions -> Flutter APP |

---

> 本文件基於專案原始碼自動分析生成，反映 v1.0.0 版本之架構設計。
