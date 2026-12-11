# 智慧照護系統 (Smart Elderly Care System)

## 目錄

1. [專案簡介](#1-專案簡介)
2. [注意事項](#2-注意事項)
3. [開發環境需求](#3-開發環境需求)
4. [依賴安裝](#4-依賴安裝)
5. [環境設定](#5-環境設定)
6. [開啟流程](#6-開啟流程)
7. [關閉流程](#7-關閉流程)
8. [測試流程](#8-測試流程)
9. [常見問題排除](#9-常見問題排除)
10. [版本管理規範](#10-版本管理規範)
11. [授權與聯絡](#11-授權與聯絡)

---

## 1. 專案簡介

本專案為一套完整的智慧長者照護系統，整合穿戴式硬體裝置、行動應用程式、雲端服務與人工智慧模型，為長者提供即時健康監測與安全守護。

### 系統架構

```
+------------------+       +-----------------+       +------------------+
|   ESP32 穿戴裝置  | ----> |  Firebase 雲端   | <---- |  Flutter APP      |
|  (感測器資料採集)  |       |  (資料儲存/運算)  |       |  (照護者介面)      |
+------------------+       +-----------------+       +------------------+
        |                         |
        v                         v
  LINE Notify             Cloud Functions
  (緊急通知)              (自動化處理)
```

### 核心功能

| 功能模組 | 說明 |
|----------|------|
| GPS 即時定位 | 透過 NEO-6M 模組追蹤長者位置 |
| 跌倒偵測 | MPU6050 加速度計 + TFLite AI 模型判定跌倒事件 |
| 心率血氧監測 | MAX30102 感測器即時量測心率與 SpO2 |
| 電子圍欄 | 設定安全區域，越界時自動發送警報 |
| 用藥提醒 | Cloud Functions 定時推播用藥通知 |
| LINE 緊急通知 | 跌倒、健康異常、越界等事件即時推送至 LINE |
| 雲端資料同步 | 所有感測器資料即時同步至 Firebase |
| 照護者 APP | Flutter 跨平台應用，提供地圖、健康圖表、警報歷史等介面 |

### 專案目錄結構

```
output/
├── esp32/
│   └── smart_care_system/       # ESP32 Arduino 韌體
│       ├── smart_care_system.ino # 主程式
│       └── config.h              # 硬體與網路設定
├── flutter_app/                  # Flutter 行動應用程式
│   ├── lib/
│   │   ├── main.dart             # 應用入口
│   │   ├── config/app_config.dart # 應用設定
│   │   ├── screens/              # 各功能頁面
│   │   └── services/             # 服務層
│   └── pubspec.yaml              # Flutter 依賴宣告
├── firebase/
│   ├── cloud_functions/index.js  # Cloud Functions
│   ├── firebase_rules.json       # Realtime Database 規則
│   └── firestore_rules.txt       # Firestore 安全規則
└── ai_model/
    ├── train_fall_detection.py   # AI 模型訓練腳本
    ├── requirements.txt          # Python 依賴
    └── README.md                 # 模型說明
```
## 2. 注意事項

### 2.1 安全性

- **API 金鑰與密鑰禁止寫死於正式環境**：`config.h` 中的 `WIFI_PASSWORD`、`FIREBASE_AUTH`、`LINE_NOTIFY_TOKEN` 以及 `app_config.dart` 中的 `GOOGLE_MAPS_API_KEY` 均為佔位符，僅供開發測試使用。正式部署時應透過環境變數或安全金鑰管理服務注入。
- **Firebase Database Secret 已過時**：建議改用 Firebase Admin SDK 搭配服務帳戶金鑰進行伺服器端驗證。
- **HTTPS 傳輸**：ESP32 與 Firebase、LINE Notify 的通訊均應使用 HTTPS，確認憑證驗證已啟用。

### 2.2 Firebase 專案

- 必須先建立 Firebase 專案並啟用以下服務：Realtime Database、Cloud Firestore、Authentication、Cloud Functions、Cloud Messaging。
- 部署安全規則前，請先在 Firebase Console 測試規則以避免鎖定資料存取。
- Cloud Functions 需使用 Blaze（按量付費）方案才能部署排程函式。

### 2.3 Google Maps API

- 需在 Google Cloud Console 啟用 Maps SDK for Android 與 Maps SDK for iOS。
- **必須綁定帳單帳戶**，否則 API 金鑰無法正常運作。
- 建議設定 API 金鑰的應用程式限制（限定套件名稱 / Bundle ID）以防濫用。

### 2.4 LINE Notify

- LINE Notify Token 需至 [LINE Notify 官方網站](https://notify-bot.line.me/) 申請。
- 每組 Token 綁定特定群組或個人帳號，請依照護者需求產生對應 Token。
- Token 有效期間為永久，但可隨時於 LINE Notify 管理頁面撤銷。

### 2.5 ESP32 硬體接線

- 接線必須與 `config.h` 中定義的腳位一致，錯誤接線可能損壞元件。
- 硬體接線對照表：

| 感測器模組 | 感測器腳位 | ESP32 GPIO |
|-----------|-----------|-----------|
| NEO-6M GPS | TX | GPIO 16 (RX2) |
| NEO-6M GPS | RX | GPIO 17 (TX2) |
| MPU6050 | SDA | GPIO 21 |
| MPU6050 | SCL | GPIO 22 |
| MAX30102 | SDA | GPIO 21 (共用 I2C) |
| MAX30102 | SCL | GPIO 22 (共用 I2C) |

### 2.6 整合測試

- 請先逐一測試各模組（WiFi、GPS、MPU6050、MAX30102、Firebase 連線、LINE 通知），確認單一模組運作正常後再進行全系統整合。
- ESP32 的 RAM 有限（約 520KB），同時載入 TFLite 模型與所有感測器驅動程式時需注意記憶體使用量。

### 2.7 資料隱私

- 本系統收集長者的即時位置、健康數據等敏感個人資訊，部署前須確認符合當地個人資料保護法規（如台灣個資法）。
- Firebase 安全規則已設定為僅允許授權用戶與對應照護者存取資料，請勿放寬規則。
- 建議定期清除過期的健康紀錄與位置歷史。

### 2.8 電源與續航

- ESP32 搭配 GPS + IMU + MAX30102 持續運作時功耗較高，建議使用至少 1000mAh 鋰電池。
- 可透過調整 `config.h` 中的更新間隔（如 `GPS_UPDATE_INTERVAL_MS`、`FIREBASE_SYNC_INTERVAL_MS`）來延長續航時間。
- 考慮在無動作時啟用 ESP32 的 Light Sleep 模式以降低功耗。
## 3. 開發環境需求

### 3.1 作業系統

| 作業系統 | 支援狀態 |
|----------|---------|
| Windows 11 | 推薦（完整支援所有工具鏈） |
| macOS 13+ | 支援（Flutter iOS 開發需 Xcode） |
| Ubuntu 22.04+ | 支援（僅限 Android 建置） |

### 3.2 ESP32 開發環境

| 項目 | 版本 / 資訊 |
|------|------------|
| Arduino IDE | 2.x 以上 |
| ESP32 Board Manager URL | `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json` |
| ESP32 Board Package | `esp32 by Espressif Systems` v2.0.x 以上 |
| 開發板型號 | ESP32 Dev Module（或依實際硬體選擇） |
| USB 驅動程式 | CP2102 或 CH340（依開發板晶片而定） |

### 3.3 Flutter 開發環境

| 項目 | 版本需求 |
|------|---------|
| Flutter SDK | >= 3.10.0 |
| Dart SDK | >= 3.0.0, < 4.0.0 |
| Android SDK | API Level 21 以上 |
| Android Studio | 最新穩定版（用於 Android SDK 管理） |
| Xcode | 15.0 以上（僅 macOS，iOS 開發需要） |

### 3.4 Python 環境

| 項目 | 版本需求 |
|------|---------|
| Python | 3.9 以上 |
| TensorFlow | >= 2.12.0 |
| NumPy | >= 1.23.0 |
| scikit-learn | >= 1.2.0 |

### 3.5 Node.js 與 Firebase CLI

| 項目 | 版本需求 |
|------|---------|
| Node.js | 18.x 以上（Cloud Functions 執行環境需求） |
| npm | 9.x 以上 |
| Firebase CLI | 最新版 |
## 4. 依賴安裝

### 4.1 ESP32 Arduino 函式庫

在 Arduino IDE 中，透過「程式庫管理員」(Library Manager) 安裝以下函式庫：

| 函式庫名稱 | 用途 |
|-----------|------|
| TinyGPS++ | GPS NMEA 資料解析 |
| Adafruit MPU6050 | MPU6050 六軸感測器驅動 |
| SparkFun MAX3010x Sensor Library | MAX30102 心率血氧感測器驅動 |
| Firebase ESP32 Client | ESP32 Firebase Realtime Database 連線 |
| ArduinoJson | JSON 資料序列化與解析 |
| TensorFlowLite_ESP32 | TFLite Micro 推論引擎（ESP32 專用） |

安裝步驟：

1. 開啟 Arduino IDE，前往 **工具 > 管理程式庫**
2. 逐一搜尋上述函式庫名稱並安裝最新穩定版

### 4.2 Flutter 套件

Flutter 套件已定義於 `flutter_app/pubspec.yaml`，執行以下指令自動安裝：

```bash
cd flutter_app
flutter pub get
```

完整套件清單：

| 套件名稱 | 版本 | 用途 |
|----------|------|------|
| firebase_core | ^2.24.0 | Firebase 核心初始化 |
| firebase_auth | ^4.16.0 | Firebase 身份驗證 |
| cloud_firestore | ^4.14.0 | Cloud Firestore 資料庫操作 |
| firebase_messaging | ^14.7.0 | FCM 推播通知 |
| google_maps_flutter | ^2.5.3 | Google Maps 地圖元件 |
| geolocator | ^10.1.0 | 裝置定位服務 |
| geocoding | ^2.1.1 | 地理編碼（座標轉地址） |
| flutter_local_notifications | ^16.3.0 | 本地端通知 |
| provider | ^6.1.1 | 狀態管理 |
| fl_chart | ^0.66.0 | 健康數據圖表繪製 |
| intl | ^0.19.0 | 國際化與日期格式化 |
| uuid | ^4.2.1 | UUID 生成 |
| shared_preferences | ^2.2.2 | 本地鍵值儲存 |
| cupertino_icons | ^1.0.6 | iOS 風格圖示 |

### 4.3 Python 套件（AI 模型訓練）

```bash
cd ai_model
pip install -r requirements.txt
```

`requirements.txt` 內容：

```
tensorflow>=2.12.0
numpy>=1.23.0
scikit-learn>=1.2.0
```

建議使用虛擬環境：

```bash
python -m venv venv
source venv/bin/activate    # Linux / macOS
venv\Scripts\activate       # Windows
pip install -r requirements.txt
```

### 4.4 Node.js 套件（Cloud Functions）

```bash
cd firebase/cloud_functions
npm install
```

主要依賴：

| 套件 | 用途 |
|------|------|
| firebase-functions | Cloud Functions SDK |
| firebase-admin | Firebase Admin SDK（資料庫、訊息推送） |

### 4.5 Firebase CLI

```bash
npm install -g firebase-tools
firebase login
```

驗證安裝：

```bash
firebase --version
```
## 5. 環境設定

### 5.1 Firebase 專案建立

1. 前往 [Firebase Console](https://console.firebase.google.com/)，點選「新增專案」
2. 輸入專案名稱，依提示完成建立
3. 啟用以下服務：
   - **Authentication**：啟用「電子郵件/密碼」登入方式
   - **Realtime Database**：建立資料庫，選擇區域（建議 `asia-southeast1`）
   - **Cloud Firestore**：建立資料庫，選擇與 Realtime Database 同區域
   - **Cloud Messaging**：預設啟用，無需額外設定
4. 在專案設定中取得以下資訊：
   - Firebase Host（格式：`your-project-id.firebaseio.com`）
   - Database Secret（位於專案設定 > 服務帳戶 > 資料庫密碼）
5. 下載 `google-services.json`（Android）放入 `flutter_app/android/app/`
6. 下載 `GoogleService-Info.plist`（iOS）放入 `flutter_app/ios/Runner/`

### 5.2 config.h 設定（ESP32）

開啟 `esp32/smart_care_system/config.h`，填入以下欄位：

```cpp
// WiFi 設定
#define WIFI_SSID "你的WiFi名稱"
#define WIFI_PASSWORD "你的WiFi密碼"

// Firebase 設定
#define FIREBASE_HOST "your-project-id.firebaseio.com"
#define FIREBASE_AUTH "你的Firebase資料庫密碼"

// LINE Notify 設定
#define LINE_NOTIFY_TOKEN "你的LINE_Notify_Token"

// 電子圍欄中心座標（依長者住所設定）
#define GEOFENCE_CENTER_LAT 25.0330    // 緯度
#define GEOFENCE_CENTER_LNG 121.5654   // 經度
#define GEOFENCE_RADIUS_M 500.0        // 半徑（公尺）
```

### 5.3 app_config.dart 設定（Flutter）

開啟 `flutter_app/lib/config/app_config.dart`，填入 Google Maps API 金鑰：

```dart
static const String GOOGLE_MAPS_API_KEY = '你的Google_Maps_API_Key';
```

### 5.4 Google Maps API 設定

1. 前往 [Google Cloud Console](https://console.cloud.google.com/)
2. 建立專案或選擇現有專案
3. 前往「API 和服務 > 資料庫」，啟用以下 API：
   - Maps SDK for Android
   - Maps SDK for iOS
   - Geocoding API
4. 前往「API 和服務 > 憑證」，建立 API 金鑰
5. **綁定帳單帳戶**（必要步驟，否則 API 無法使用）
6. 建議設定應用程式限制以保護金鑰
7. 將金鑰填入 `app_config.dart` 的 `GOOGLE_MAPS_API_KEY`
8. Android 端另需將金鑰填入 `flutter_app/android/app/src/main/AndroidManifest.xml`：
   ```xml
   <meta-data
       android:name="com.google.android.geo.API_KEY"
       android:value="你的Google_Maps_API_Key"/>
   ```

### 5.5 LINE Notify Token 設定

1. 前往 [LINE Notify](https://notify-bot.line.me/)
2. 以 LINE 帳號登入
3. 點選「個人頁面 > 發行權杖」
4. 輸入權杖名稱，選擇要接收通知的聊天室（個人或群組）
5. 點選「發行」，複製產生的 Token
6. 將 Token 填入 `config.h` 的 `LINE_NOTIFY_TOKEN`

### 5.6 Firebase 安全規則部署

初始化 Firebase 專案目錄並部署規則：

```bash
cd firebase
firebase init

# 部署 Realtime Database 規則
firebase deploy --only database:rules

# 部署 Firestore 規則
firebase deploy --only firestore:rules

# 部署 Cloud Functions
cd cloud_functions
npm install
cd ..
firebase deploy --only functions
```

部署前請確認 `firebase_rules.json` 與 `firestore_rules.txt` 中的規則符合需求。
## 6. 開啟流程

請依照以下順序啟動系統，確保每一步驟成功後再進行下一步。

### 步驟 1：Firebase 設定與部署

```bash
# 1.1 登入 Firebase
firebase login

# 1.2 初始化專案（在 firebase/ 目錄下執行）
cd firebase
firebase init

# 1.3 部署安全規則
firebase deploy --only database:rules
firebase deploy --only firestore:rules

# 1.4 部署 Cloud Functions
cd cloud_functions
npm install
cd ..
firebase deploy --only functions
```

部署完成後，至 Firebase Console 確認：
- Realtime Database 規則已更新
- Firestore 規則已更新
- Cloud Functions 已上線（應可看到 `onLocationUpdate`、`onFallDetected`、`onHealthDataUpdate`、`scheduledMedicationReminder`、`manualHealthCheck` 等函式）

### 步驟 2：AI 模型訓練與匯出

```bash
# 2.1 進入 AI 模型目錄
cd ai_model

# 2.2 建立虛擬環境（建議）
python -m venv venv
source venv/bin/activate    # Windows: venv\Scripts\activate

# 2.3 安裝依賴
pip install -r requirements.txt

# 2.4 執行訓練腳本
python train_fall_detection.py
```

訓練完成後，確認產生以下檔案：

| 檔案 | 說明 |
|------|------|
| `fall_detection_model/` | Keras SavedModel |
| `fall_detection.tflite` | TFLite 量化模型 |
| `fall_detection_model.h` | C 標頭檔（ESP32 用） |
| `scaler_params.npz` | 資料標準化參數 |

```bash
# 2.5 將模型標頭檔複製到 ESP32 專案
cp fall_detection_model.h ../esp32/smart_care_system/
```

### 步驟 3：ESP32 韌體編譯與上傳

1. 開啟 Arduino IDE
2. 前往 **檔案 > 開啟**，選擇 `esp32/smart_care_system/smart_care_system.ino`
3. 確認 `config.h` 中所有設定值已填寫完畢（參考第 5.2 節）
4. 前往 **工具**，設定：
   - 開發板：`ESP32 Dev Module`
   - Upload Speed：`921600`
   - Flash Size：`4MB (32Mb)`
   - Port：選擇 ESP32 連接的序列埠
5. 點選 **上傳** 按鈕
6. 上傳成功後，開啟序列埠監控器（鮑率 115200），確認看到初始化訊息：
   ```
   ========================================
     智慧長照系統 v1.0
     Smart Elderly Care System
   ========================================
   ```

### 步驟 4：Flutter APP 建置與安裝

```bash
# 4.1 進入 Flutter 專案目錄
cd flutter_app

# 4.2 安裝依賴
flutter pub get

# 4.3 確認環境
flutter doctor

# 4.4 建置 Android APK
flutter build apk --release

# 4.5 或直接執行於連接的裝置
flutter run
```

確認 APP 啟動後可看到首頁畫面，並於日誌中確認 Firebase 初始化成功。

### 步驟 5：系統整合測試

1. 確認 ESP32 已開機並連上 WiFi（序列埠顯示 `[系統] WiFi 連線成功`）
2. 確認 GPS 模組已定位（序列埠顯示經緯度與衛星數）
3. 開啟 Flutter APP，前往地圖頁面，確認可看到裝置位置
4. 前往健康頁面，確認心率與血氧數據正常顯示
5. 確認 Firebase Console 中 Realtime Database 有資料寫入

### 步驟 6：驗證端對端資料流

完整資料流驗證：

```
ESP32 感測器 --> WiFi --> Firebase Realtime DB --> Cloud Functions --> FCM 推播 --> Flutter APP
                                                          |
                                                          v
                                                    LINE Notify
```

1. 模擬跌倒動作，確認 LINE 收到跌倒警報通知
2. 確認 APP 的警報歷史頁面出現新紀錄
3. 將裝置帶離圍欄範圍，確認收到越界警報
4. 在 Firebase Console 確認 `alerts` 節點有對應紀錄
## 7. 關閉流程

### 7.1 ESP32 裝置關機

1. 若使用 USB 供電：直接拔除 USB 連接線
2. 若使用電池供電：關閉電源開關或斷開電池連接
3. 關機前無需特殊操作，系統不會因斷電導致資料損壞（資料已同步至雲端）

### 7.2 Firebase 服務

- **建議保持運行**：Firebase 服務為雲端託管，無需手動關閉。即使 ESP32 離線，Cloud Functions 仍會處理已排程的用藥提醒。
- 若需暫停服務以節省費用：
  ```bash
  # 停用 Cloud Functions
  firebase functions:delete onLocationUpdate
  firebase functions:delete onFallDetected
  firebase functions:delete onHealthDataUpdate
  firebase functions:delete scheduledMedicationReminder
  ```
- **注意**：刪除函式後需重新部署才能恢復功能。

### 7.3 Flutter APP 行為

- APP 退至背景後仍可接收 FCM 推播通知（依裝置系統設定而定）
- 完全關閉 APP 不影響 ESP32 與 Firebase 之間的資料同步
- 再次開啟 APP 時會自動載入最新資料

### 7.4 Cloud Functions

- Cloud Functions 為事件驅動型服務，無需手動啟停
- `scheduledMedicationReminder` 為定時排程，每分鐘自動執行一次
- 即使所有裝置離線，Cloud Functions 仍持續運作
## 8. 測試流程

### 8.1 ESP32 感測器測試

| 測試項目 | 驗證方式 | 預期結果 |
|---------|---------|---------|
| MPU6050 初始化 | 序列埠查看初始化訊息 | 顯示「MPU6050 初始化成功」 |
| MPU6050 資料讀取 | 搖動裝置，觀察序列埠加速度數值 | 數值隨動作變化，靜止時 az 約 9.8 |
| MAX30102 初始化 | 序列埠查看初始化訊息 | 顯示「MAX30102 初始化成功」 |
| MAX30102 資料讀取 | 手指放置於感測器上 | 心率 60-100 bpm，血氧 95-100% |
| GPS 模組 | 將裝置帶至戶外開闊處 | 3-5 分鐘內取得定位，衛星數 >= 4 |

### 8.2 WiFi / Firebase 連線測試

| 測試項目 | 驗證方式 | 預期結果 |
|---------|---------|---------|
| WiFi 連線 | 序列埠觀察連線狀態 | 15 秒內顯示連線成功與 IP 位址 |
| WiFi 斷線重連 | 暫時關閉路由器後重新開啟 | 自動重連（間隔 5 秒） |
| Firebase 寫入 | Firebase Console 檢查 Realtime Database | `/users/U001/` 下有即時資料更新 |
| Firebase 連線失敗恢復 | 模擬網路中斷後恢復 | 恢復後自動重新同步 |

### 8.3 GPS 定位精度測試

1. 在已知座標的位置（如 Google Maps 標記點）開機
2. 等待定位完成後，比對序列埠輸出的經緯度與已知座標
3. 誤差應在 5-10 公尺以內（開闊環境）
4. 室內環境可能無法定位，屬正常現象

### 8.4 跌倒偵測準確度測試

| 測試動作 | 預期結果 |
|---------|---------|
| 正常行走 | 不觸發跌倒警報 |
| 正常坐下 | 不觸發跌倒警報 |
| 模擬前傾跌倒（安全環境下） | 觸發跌倒警報，AI 信心度 > 0.7 |
| 快速蹲下 | 不觸發（或信心度 < 0.7 不觸發） |

- 閾值參數位於 `config.h`：`FALL_THRESHOLD_G = 2.5`、`TFLITE_CONFIDENCE_THRESHOLD = 0.7`
- 可依實際測試結果調整閾值

### 8.5 LINE 通知發送測試

1. 模擬跌倒事件，確認 LINE 群組或個人帳號收到通知
2. 確認通知內容包含時間戳與 GPS 座標
3. 模擬健康異常（心率 > 180 或血氧 < 90），確認收到健康警報
4. 確認通知延遲在 5 秒以內

### 8.6 Flutter APP 介面測試

| 頁面 | 測試內容 | 預期結果 |
|------|---------|---------|
| 首頁 (HomeScreen) | 載入與顯示 | 顯示各功能模組入口 |
| 地圖 (MapScreen) | 載入 Google Maps 與裝置位置 | 地圖正常顯示，標記點位於裝置位置 |
| 健康 (HealthScreen) | 心率、血氧、步數圖表 | 圖表正常繪製，數值即時更新 |
| 提醒 (ReminderScreen) | 用藥提醒清單 | 可新增、編輯、刪除用藥提醒 |
| 警報歷史 (AlertHistoryScreen) | 歷史警報紀錄 | 按時間排序顯示所有警報 |
| 電子圍欄 (GeofenceScreen) | 設定圍欄中心與半徑 | 地圖上顯示圍欄範圍圓形 |
| 設定 (SettingsScreen) | 系統設定 | 各設定項可正常切換與儲存 |

### 8.7 電子圍欄警報測試

1. 在 `config.h` 中設定較小的圍欄半徑（如 50 公尺）以方便測試
2. 將裝置帶離圍欄中心超過設定半徑
3. 確認序列埠顯示越界警報
4. 確認 LINE 收到越界通知
5. 確認 Firebase `alerts` 節點記錄了越界事件

### 8.8 用藥提醒測試

1. 在 Firebase Realtime Database 中新增用藥設定：
   ```json
   {
     "users/U001/medications/med001": {
       "name": "測試藥物",
       "dosage": "1 顆",
       "schedule": "目前時間+1分鐘(HH:mm格式)",
       "active": true
     }
   }
   ```
2. 等待排程時間到達，確認 APP 收到推播通知
3. 確認 Firebase `notifications` 節點有對應紀錄
## 9. 常見問題排除

### 9.1 ESP32 無法連線 WiFi

| 可能原因 | 解決方式 |
|---------|---------|
| SSID 或密碼錯誤 | 檢查 `config.h` 中的 `WIFI_SSID` 和 `WIFI_PASSWORD`，注意大小寫與空格 |
| WiFi 頻段不支援 | ESP32 僅支援 2.4GHz，確認路由器未僅開啟 5GHz |
| 路由器 MAC 過濾 | 將 ESP32 的 MAC 位址加入路由器白名單 |
| 連線逾時 | 調整 `WIFI_CONNECT_TIMEOUT_MS`（預設 15000 毫秒） |
| 距離過遠 | 將 ESP32 移近路由器，確認訊號強度足夠 |

### 9.2 GPS 無訊號

| 可能原因 | 解決方式 |
|---------|---------|
| 在室內使用 | GPS 模組需要在戶外開闊處才能接收衛星訊號 |
| 首次定位（冷啟動） | NEO-6M 冷啟動需 1-5 分鐘，請耐心等待 |
| 接線錯誤 | 確認 GPS TX 接 ESP32 GPIO 16，GPS RX 接 GPIO 17 |
| 鮑率不符 | 確認 GPS 模組鮑率為 9600（`GPS_BAUD_RATE`） |
| 模組損壞 | 確認 GPS 模組的紅色 LED 是否閃爍（表示正在搜尋衛星） |

### 9.3 Firebase 身份驗證錯誤

| 可能原因 | 解決方式 |
|---------|---------|
| Database Secret 錯誤 | 至 Firebase Console > 專案設定 > 服務帳戶 > 資料庫密碼，重新複製 |
| Firebase Host 格式錯誤 | 格式應為 `your-project-id.firebaseio.com`，不含 `https://` |
| 安全規則阻擋 | 暫時將規則設為 `.read: true, .write: true` 進行測試（測試後務必改回） |
| 專案未建立 Realtime Database | 至 Firebase Console 確認已建立 Realtime Database |

### 9.4 LINE Notify 發送失敗

| 可能原因 | 解決方式 |
|---------|---------|
| Token 無效或已撤銷 | 至 LINE Notify 管理頁面確認 Token 狀態，必要時重新發行 |
| 網路連線問題 | 確認 ESP32 可存取 `notify-api.line.me`（port 443） |
| SSL 憑證問題 | 確認 ESP32 的時間已透過 NTP 同步（憑證驗證需要正確時間） |
| 發送頻率過高 | LINE Notify 有速率限制（每小時 1000 則），避免短時間內大量發送 |

### 9.5 Flutter 建置錯誤

| 錯誤訊息 | 解決方式 |
|---------|---------|
| `google-services.json` 找不到 | 從 Firebase Console 下載並放入 `android/app/` 目錄 |
| Gradle 建置失敗 | 執行 `flutter clean && flutter pub get`，確認 Android SDK 版本 |
| Google Maps 顯示灰色 | 確認 API 金鑰已填入且帳單帳戶已啟用 |
| `Dart SDK version` 不符 | 執行 `flutter upgrade` 升級至 3.10.0 以上 |
| iOS 建置失敗 | 執行 `cd ios && pod install`，確認 Xcode 版本 |

### 9.6 AI 模型準確度不佳

| 可能原因 | 解決方式 |
|---------|---------|
| 僅使用合成資料訓練 | 收集真實跌倒與日常活動資料進行微調 |
| 閾值設定不當 | 調整 `TFLITE_CONFIDENCE_THRESHOLD`（預設 0.7），降低閾值提高召回率，提高閾值降低誤報率 |
| 感測器安裝位置不一致 | 確保感測器配戴位置與訓練資料假設一致 |
| 資料標準化參數未更新 | 重新訓練模型後，需更新 ESP32 韌體中的 `scaler_params` |
| 模型過大無法載入 | 確認模型大小 < 50KB，必要時減少神經網路層數 |
## 10. 版本管理規範

### 10.1 Git Commit 訊息格式

採用 Conventional Commits 規範，格式如下：

```
<類型>(<範圍>): <簡述>

<詳細說明（選填）>
```

### 10.2 類型定義

| 類型 | 說明 | 範例 |
|------|------|------|
| `feat` | 新增功能 | `feat(esp32): 新增計步器功能` |
| `fix` | 修復錯誤 | `fix(gps): 修正冷啟動定位逾時問題` |
| `refactor` | 重構程式碼（不改變功能） | `refactor(firebase): 重構資料同步邏輯` |
| `docs` | 文件更新 | `docs: 更新 README 安裝步驟` |
| `test` | 測試相關 | `test(fall): 新增跌倒偵測單元測試` |
| `chore` | 建置/工具/依賴變更 | `chore: 升級 Flutter SDK 至 3.16` |
| `style` | 程式碼格式調整 | `style(app): 統一縮排為 2 空格` |

### 10.3 範圍建議

| 範圍 | 對應目錄 |
|------|---------|
| `esp32` | `esp32/smart_care_system/` |
| `app` | `flutter_app/` |
| `functions` | `firebase/cloud_functions/` |
| `rules` | `firebase/` 安全規則 |
| `ai` | `ai_model/` |
| `gps` | GPS 相關模組 |
| `fall` | 跌倒偵測相關 |
| `health` | 健康監測相關 |
| `firebase` | Firebase 相關 |

### 10.4 分支策略

| 分支 | 用途 |
|------|------|
| `main` | 穩定版本，隨時可部署 |
| `develop` | 開發整合分支 |
| `feature/<名稱>` | 功能開發分支 |
| `fix/<名稱>` | 錯誤修復分支 |
## 11. 授權與聯絡

### 授權條款

本專案授權方式：待定（請依團隊或組織需求選擇適合的開源授權條款，如 MIT、Apache 2.0 等）。

### 聯絡方式

- 專案維護者：待補充
- 電子郵件：待補充
- 問題回報：請透過 Git 儲存庫的 Issue 功能提交
