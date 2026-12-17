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
| `smart_care_system.ino` | `setup()`、`loop()`、`sensorTask()` | `sensorTask`（FreeRTOS，50 Hz）讀 MPU6050、MAX30102、GPS；`loop()` 處理 WiFi、Firebase、LINE，HTTPS 卡住時不影響取樣 |
| `config.h` | — | 腳位、網路、門檻值與時間間隔設定 |
| `fall_detection.*` | `fallDetectionInit`、`fallReadImuData`、`fallDetect`、`fallIsAiEnabled`、`fallGetStepCount` | 50 筆滑動視窗 + Z-score 標準化後送 TFLite 推論；若尚未產生模型標頭檔，自動改用加速度／角速度閾值判斷 |
| `health_monitor.*` | `healthMonitorInit`、`healthMonitorUpdate`、`healthMonitorRead`、`healthIsAbnormal` | MAX30102 持續輪詢計算心率與血氧；無有效量測時回報無效，不填假值 |
| `gps_module.*` | `gpsInit`、`gpsUpdate`、`gpsGetData`、`gpsGetEpochMs` | NEO-6M 解析；超過 5 秒未更新的定位視為無效 |
| `geofence.*` | `geofenceSetZones`、`geofenceCheck`、`geofenceCalcDistance` | 每分鐘下載 App 設定的圍欄（最多 5 個），離開所有圍欄時發 LINE 通知；下載到之前用 `config.h` 的預設圍欄 |
| `firebase_sync.*` | `firebaseInit`、`firebaseSyncData`、`firebaseSendFallEvent`、`firebaseRegisterDevice`、`firebaseFetchGeofences` | 讀寫 Realtime Database（路徑見第 4 節） |
| `notification.*` | `notifySendFallAlert`、`notifySendGeofenceAlert`、`notifySendMessage` | LINE Messaging API push；同類型 5 分鐘節流，跌倒每次都發送；用 DigiCert Global Root G3 驗證 LINE 伺服器憑證 |
| `wifi_manager.*` | `wifiInit`、`wifiEnsureConnection`、`wifiInitTime`、`wifiGetEpochMs` | WiFi 非阻塞重連；重連後重新同步 NTP；時間未同步時回傳 0 |

主要參數（`config.h`）：IMU 取樣 50 Hz、模型輸入 300 個特徵（50 × 6）、TFLite 記憶體 24 KB、AI 信心門檻 0.7、跌倒警報 30 秒後重新啟用、Firebase 同步每 10 秒。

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
| `/users/{elderId}/fallEvents/{id}` | 新增 | timestamp, latitude, longitude, gpsValid, confidence |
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

