# 智慧長者照護系統｜系統架構說明

各部分的分工、資料流和資料結構。安裝與部署步驟見 [README.md](README.md)。

## 1. 整體架構

```
ESP32 穿戴裝置 ──(Realtime Database)──> Cloud Functions ──(Firestore + FCM)──> Flutter 照護者 App
      │                                    │
      │                                    ├─ 心率／血氧異常判斷
      │                                    ├─ 電子圍欄越界判斷（使用 App 設定的圍欄）
      │                                    ├─ 圍欄設定同步回 RTDB，給裝置下載
      │                                    ├─ 配對碼驗證、綁定照護者
      │                                    └─ 用藥提醒排程推播
      └──(LINE Messaging API)──> 家屬 LINE（跌倒、健康異常）
```

| 子系統 | 技術 | 職責 |
|--------|------|------|
| 穿戴裝置 | ESP32、MPU6050、MAX30102、NEO-6M、TFLite Micro | 感測、跌倒偵測、上傳資料、LINE 緊急通知 |
| 雲端 | Firebase Realtime Database、Cloud Functions（Node.js 20）、Firestore、FCM | 接收裝置資料、判斷警報、推播 |
| 照護者 App | Flutter、Firebase Auth（匿名）、Google Maps | 即時狀態、地圖、健康圖表、警報、圍欄與提醒設定 |
| AI 模型 | TensorFlow／Keras → TFLite（float32） | 以 50 筆 × 6 軸 IMU 時間窗判斷跌倒 |

## 2. ESP32 韌體（`esp32/smart_care_system/`）

| 檔案 | 主要函式 | 說明 |
|------|---------|------|
| `smart_care_system.ino` | `setup()`、`loop()`、`sensorTask()` | `sensorTask`（FreeRTOS，50 Hz）讀感測器、跌倒偵測、按鈕；`loop()` 處理求救／跌倒事件與每秒的網路工作，HTTPS 卡住時不影響取樣和按鈕 |
| `config.h` | — | 功能開關（`ENABLE_*`）、帳號、腳位、門檻值與時間間隔 |
| `fall_detection.*` | `fallDetectionInit`、`fallDetect`、`fallIsAiEnabled`、`fallGetStepCount`、`fallGetLastImu` | MPU6050 讀取；50 筆滑動視窗 + Z-score 標準化後送 TFLite 推論；沒有模型標頭檔時改用閾值判斷 |
| `alarm.*` | `alarmInit`、`alarmUpdate`、`alarmStartFallCountdown` | 按鈕、蜂鳴器、LED：長按 2 秒求救；偵測到跌倒馬上發出叫聲並倒數 15 秒，按一下取消誤報，沒人按才確認並通知 |
| `health_monitor.*` | `healthMonitorInit`、`healthMonitorUpdate`、`healthMonitorRead` | MAX30102 心率血氧（`ENABLE_HEALTH`）；無有效量測時回報無效，不填假值 |
| `location.*` | `gpsUpdate`、`gpsGetData`、`geofenceSetZones`、`geofenceCheck` | NEO-6M GPS（`ENABLE_GPS`）與電子圍欄；超過 5 秒未更新的定位視為無效 |
| `network.*` | `networkInit`、`networkLoop`、`firebaseSyncData`、`firebaseSendFallEvent`、`firebaseSendSosEvent`、`lineSendFallAlert`、`lineSendSosAlert` | WiFi 重連與 NTP 校時；Firebase 與 LINE 共用一個 HTTPS 函式（Firebase 走 REST API，不用 Firebase 函式庫）；分別用 GTS Root R1、DigiCert Global Root G3 驗證憑證。功能關閉時把要上傳／發送的內容印在序列埠 |

主要參數（`config.h`）：IMU 取樣 50 Hz、模型輸入 300 個特徵（50 × 6）、TFLite 記憶體 24 KB、AI 信心門檻 0.7、跌倒取消倒數 15 秒、跌倒警報 30 秒後重新啟用、Firebase 同步每 10 秒。

韌體 v2.0 起，原本的 `wifi_manager`、`firebase_sync`、`notification` 合併為 `network`，`gps_module`、`geofence` 合併為 `location`，並移除 Firebase ESP32 Client 函式庫（約數百 KB），讓程式放得進 ESP32 預設的程式空間。

## 3. 雲端（`firebase/`）

| 函式 | 觸發 | 動作 |
|------|------|------|
| `onHealthDataCreate` | RTDB `/users/{elderId}/healthData/{id}` 新增 | 寫入 Firestore `health_records`；心率 < 50 或 > 120、血氧 < 90 時建立警報 |
| `onLocationWrite` | RTDB `/users/{elderId}/location` 寫入 | 寫入 Firestore `locations`；比對啟用中的 `geofences`，僅在「圍欄內 → 圍欄外」時建立 `geofenceExit` 警報 |
| `onFallEventCreate` | RTDB `/users/{elderId}/fallEvents/{id}` 新增 | 建立 critical 等級 `fall` 警報 |
| `scheduledReminderCheck` | 每 5 分鐘（Asia/Taipei） | 推播到期的用藥／行程提醒，記錄 `lastNotifiedAt` 避免重複 |
| `manualHealthCheck` | App 呼叫（Callable） | 驗證呼叫者為該長者的照護者後，回傳 `/users/{elderId}/latest` |
| `onGeofenceWrite` | Firestore `geofences/{id}` 變動 | 把該長者啟用中的圍欄寫到 RTDB `/users/{elderId}/geofences` |
| `onBindRequestCreate` | Firestore `bindRequests/{uid}` 新增 | 比對 RTDB `/users/{elderId}/device/pairingCode`，正確就把長者加入 `caregivers/{uid}.elderIds`；10 分鐘內錯 5 次暫時鎖住 |

警報共用流程：同一長者、同類型 5 分鐘內只發一次（跌倒除外）→ 寫入 Firestore `alerts` → 查詢 `caregivers` 中負責此長者的 FCM token 推播 → 自動清除失效 token。

安全規則：

- `database.rules.json`：用戶端一律不可讀寫（裝置以 Database Secret 寫入、Functions 以 Admin 權限存取）。
- `firestore.rules`：照護者只能存取 `caregivers/{uid}.elderIds` 內長者的資料，`elderIds` 只有 Cloud Functions 能寫；`health_records`、`locations` 對用戶端唯讀；`alerts` 只能更新 `isRead`／`isResolved`。
- `firestore.indexes.json`：App 查詢所需的複合索引。

## 4. 資料結構

完整範例見 [`firebase/database_structure.json`](firebase/database_structure.json)。

**Realtime Database**

| 路徑 | 寫入方式 | 欄位 |
|------|---------|------|
| `/users/{elderId}/latest` | 覆寫 | timestamp, heartRate, spO2, steps, latitude, longitude, gpsValid, healthValid, fallDetected |
| `/users/{elderId}/healthData/{id}` | 新增 | timestamp, heartRate, spO2, steps |
| `/users/{elderId}/location` | 覆寫 | timestamp, latitude, longitude, speed, satellites |
| `/users/{elderId}/fallEvents/{id}` | 新增 | timestamp, latitude, longitude, gpsValid, confidence, impactG（衝擊加速度，g） |
| `/users/{elderId}/device` | 裝置覆寫 | pairingCode, firmware |
| `/users/{elderId}/geofences/{geofenceId}` | Functions（裝置讀取） | lat, lng, radius |
| `/bindAttempts/{elderId}` | Functions | 配對碼錯誤次數與時間窗 |
| `/geofenceState/{elderId}/{geofenceId}` | Functions | 是否在圍欄內 |
| `/alertThrottle/{elderId}/{type}` | Functions | 上次警報時間 |

`timestamp` 為 epoch 毫秒；裝置時間尚未同步時省略，由 Functions 以伺服器時間補上。

**Firestore（App 讀取）**

| 集合 | 寫入者 | 主要欄位 |
|------|-------|---------|
| `health_records` | Functions | userId, heartRate, spO2, steps, recordedAt |
| `locations` | Functions | userId, latitude, longitude, speed, timestamp |
| `alerts` | Functions／App（SOS） | userId, type, severity, title, message, latitude, longitude, isRead, isResolved, createdAt |
| `geofences` | App | userId, name, centerLatitude, centerLongitude, radiusMeters, isActive, createdAt |
| `reminders` | App | userId, title, description, type, scheduledTime, isRecurring, recurringPattern, isCompleted, createdAt |
| `users/{elderId}` | App | 長者基本資料與緊急聯絡人 |
| `caregivers/{uid}` | App（fcmToken）／Functions（elderIds） | elderIds, fcmToken, updatedAt |
| `bindRequests/{uid}` | App 建立、Functions 處理 | elderId, pairingCode, createdAt, status, reason |

## 5. 照護者 App（`flutter_app/lib/`）

| 目錄 | 內容 |
|------|------|
| `config/app_config.dart` | 長者 ID 與配對碼（`ELDER_ID`、`ELDER_PAIRING_CODE`，需與裝置 `USER_ID`、`PAIRING_CODE` 一致）、集合名稱、健康門檻 |
| `models/user_data.dart` | `UserData`、`HealthData`、`LocationData`、`GeofenceData`、`Reminder`、`AlertRecord` |
| `services/` | `auth_service`（匿名登入、用配對碼綁定長者）、`firebase_service`（Firestore 存取）、`notification_service`（FCM 與本地通知）、`location_service`（手機定位，用於設定圍欄中心） |
| `screens/` | 首頁、地圖、健康圖表、警報紀錄、電子圍欄、用藥提醒、設定 |
| `widgets/` | 健康卡片、警報項目 |

首次建置需依 [`flutter_app/SETUP.md`](flutter_app/SETUP.md) 產生 `android/`、`ios/` 與 `firebase_options.dart`。

## 6. AI 跌倒偵測模型（`ai_model/`）

1. `train_fall_detection.py`：以程式產生模擬的 6 軸 IMU 資料（日常活動與跌倒兩類）→ 訓練 Keras 模型（`fall_detection_model.keras`）→ 轉換為 float32 TFLite（`fall_detection.tflite`）→ 匯出標準化參數（`scaler_params.npz`）→ 直接輸出 ESP32 標頭檔 `esp32/smart_care_system/fall_detection_model.h`。
2. `convert_to_header.py`：可單獨將既有 `.tflite` 與標準化參數轉成標頭檔。
3. 裝置端以相同的取樣率（50 Hz）、單位與標準化參數前處理後推論。

## 7. 門檻值

| 項目 | 數值 | 使用位置 |
|------|------|---------|
| 心率正常範圍 | 50–120 bpm | `config.h`、`index.js`、`app_config.dart` |
| 血氧警戒 | < 90 % | 同上 |
| 同類型警報間隔 | 5 分鐘（跌倒不限） | 裝置 LINE 通知、Cloud Functions |

