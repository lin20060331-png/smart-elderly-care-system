# 智慧長者照護系統（Smart Elderly Care System）

> **2026 智慧醫護創新科技全國應用大賽　創新科技組　第二名**

**[▶ 實機資料網頁](https://lin20060331-png.github.io/smart-elderly-care-system/)**：貼上資料庫密鑰後顯示 ESP32 上傳的即時加速度、跌倒與求救紀錄，可切換 AI。沒有硬體請看[模擬展示](https://lin20060331-png.github.io/smart-elderly-care-system/demo.html)。

長者配戴 ESP32 裝置，跌倒、走出設定範圍或心率血氧異常時，照護者會在 Flutter App 收到推播，家屬也會收到 LINE 通知。跌倒判斷先用加速度閾值篩選，再用公開資料集 SisFall 訓練的 TFLite 模型確認，雲端使用 Firebase。

### 專案背景與個人分工

- **開發時間**：2026 年，團隊參加 2026 智慧醫護創新科技全國應用大賽，獲創新科技組第二名。
- **本 repo**：賽後整理公開的版本，因此 commit 紀錄從整理時才開始，不代表實際開發歷程。
- **本人（[@lin20060331-png](https://github.com/lin20060331-png)）負責**：Flutter 照護者 App 與 Firebase 雲端（Cloud Functions、Firestore／Realtime Database 資料結構與安全規則、FCM 推播）。
  - App：`flutter_app/`
  - 雲端：`firebase/`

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

### 系統架構

```
+------------------+  RTDB   +----------------------+ Firestore +------------------+
|  ESP32 穿戴裝置   | ------> |  Firebase             | --------> |  Flutter 照護者 App |
| GPS／IMU／心率血氧 |         |  Realtime Database    |   + FCM   | 地圖／健康圖表／警報 |
| TFLite 跌倒偵測   |         |  → Cloud Functions    |  推播     | 電子圍欄／用藥提醒   |
+------------------+         |  （警報判斷、圍欄檢查） |           +------------------+
        |                    +----------------------+
        v
  LINE Messaging API（緊急通知）
```

資料流程：

1. ESP32 將感測資料寫入 Realtime Database（`/users/{長者ID}/latest`、`healthData`、`location`、`fallEvents`）。
2. Cloud Functions 監聽上述節點，將資料整理寫入 Firestore（`health_records`、`locations`），並判斷心率血氧異常、跌倒、離開電子圍欄，產生 `alerts` 並以 FCM 推播給照護者。
3. Flutter App 以匿名登入，讀取 Firestore 顯示即時狀態，並可設定電子圍欄與用藥提醒。
4. 跌倒與異常事件同時由 ESP32 直接透過 LINE Messaging API 通知家屬。

完整欄位定義請見 [`firebase/database_structure.json`](firebase/database_structure.json)。

### 功能

- 定位：NEO-6M GPS
- 跌倒偵測：MPU6050 先用加速度閾值篩選，再用 TFLite 模型確認
- 心率、血氧：MAX30102
- 電子圍欄：在 App 設定範圍，離開時發警報
- 用藥／行程提醒：Cloud Functions 每 5 分鐘檢查一次，到期就推播
- LINE 通知：跌倒、健康異常時由 ESP32 直接透過 LINE Messaging API 發送
- 照護者 App（Flutter）：地圖、健康圖表、警報紀錄、圍欄與提醒設定

### 專案目錄結構

```
smart-elderly-care-system/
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
│   ├── pubspec.yaml              # Flutter 依賴宣告
│   └── SETUP.md                  # App 建置步驟（產生 android/ios、flutterfire configure）
├── firebase/
│   ├── firebase.json             # Firebase CLI 部署設定
│   ├── .firebaserc               # 專案 ID（請改成自己的）
│   ├── cloud_functions/          # Cloud Functions（index.js、package.json）
│   ├── database.rules.json       # Realtime Database 規則
│   ├── firestore.rules           # Firestore 安全規則
│   ├── firestore.indexes.json    # Firestore 複合索引
│   └── database_structure.json   # 資料結構說明
└── ai_model/
    ├── train_fall_detection.py   # AI 模型訓練腳本（SisFall）
    ├── sisfall_dataset.py        # SisFall 載入、座標轉換與切窗
    ├── metrics.json              # 測試結果
    ├── convert_to_header.py      # 將 .tflite 轉為 ESP32 標頭檔
    ├── requirements.txt          # Python 依賴
    └── README.md                 # 模型說明
```


## 2. 注意事項

### 2.1 安全性

- **金鑰與密碼**：裝置的帳號密碼寫在 `secrets.h`（`.gitignore` 已排除）。`config.h` 的 `WIFI_PASSWORD`、`FIREBASE_AUTH`、`LINE_CHANNEL_ACCESS_TOKEN`、`PAIRING_CODE` 和 `app_config.dart` 的 `GOOGLE_MAPS_API_KEY`、`ELDER_PAIRING_CODE` 在 repo 裡都是佔位字串，燒錄或建置前換成自己的值，真正的值不要 commit。
- **Firebase Database Secret**：裝置用 Database Secret 寫入 Realtime Database，這把密鑰可以讀寫整個資料庫，只放在裝置的 `config.h`，不要外流。
- **HTTPS**：ESP32 連 Firebase 與 LINE 時會用內建的根憑證（GTS Root R1、DigiCert Global Root G3）驗證伺服器（`network.cpp`）。
- **照護者綁定**：App 匿名登入後，用長者 ID 和裝置的配對碼申請綁定，由 Cloud Functions 比對裝置登記的配對碼，正確才把長者加入 `caregivers/{uid}.elderIds`；App 不能自己改 `elderIds`。同一位長者 10 分鐘內配對碼錯誤 5 次就會暫時鎖住。

### 2.2 Firebase 專案

- 必須先建立 Firebase 專案並啟用以下服務：Realtime Database、Cloud Firestore、Authentication、Cloud Functions、Cloud Messaging。
- 部署安全規則前，請先在 Firebase Console 測試規則以避免鎖定資料存取。
- Cloud Functions 需使用 Blaze（按量付費）方案才能部署排程函式。

### 2.3 Google Maps API

- 需在 Google Cloud Console 啟用 Maps SDK for Android 與 Maps SDK for iOS。
- **必須綁定帳單帳戶**，否則 API 金鑰無法正常運作。
- 建議設定 API 金鑰的應用程式限制（限定套件名稱 / Bundle ID）以防濫用。

### 2.4 LINE 通知

- LINE Notify 已於 2025 年 3 月 31 日終止服務，本專案改用 **LINE Messaging API**（官方帳號 push message）。
- 需在 [LINE Developers](https://developers.line.biz/) 建立 Messaging API Channel，取得 Channel access token，並讓家屬加官方帳號為好友以取得其 User ID（或將官方帳號加入群組取得 Group ID）。
- Messaging API 免費方案每月有訊息則數上限，超過需升級方案。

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
| 按鈕 | 一腳 / 另一腳 | GPIO 27 / GND（使用內建上拉） |
| 蜂鳴器 | + / - | GPIO 26 / GND |
| LED | 經 220Ω 電阻 / 另一腳 | GPIO 25 / GND |

- 沒有的硬體在 `config.h` 的「功能開關」設成 0（`ENABLE_HEALTH`、`ENABLE_GPS`、`ENABLE_BUTTON`），不用接也不用裝它的函式庫。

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
| ESP32 Board Package | `esp32 by Espressif Systems` **v2.0.17**（建議；下載量小，且 TensorFlowLite_ESP32 相容性較好） |
| 開發板型號 | ESP32 Dev Module（或依實際硬體選擇） |
| USB 驅動程式 | CP2102 或 CH340（依開發板晶片而定） |

### 3.3 Flutter 開發環境

| 項目 | 版本需求 |
|------|---------|
| Flutter SDK | >= 3.22.0 |
| Dart SDK | >= 3.3.0, < 4.0.0 |
| Android SDK | API Level 21 以上 |
| Android Studio | 最新穩定版（用於 Android SDK 管理） |
| Xcode | 15.0 以上（僅 macOS，iOS 開發需要） |

### 3.4 Python 環境

| 項目 | 版本需求 |
|------|---------|
| Python | 3.9 ~ 3.12（TensorFlow 官方支援範圍） |
| TensorFlow | >= 2.15, < 2.20 |
| NumPy | >= 1.23, < 2.2 |
| scikit-learn | >= 1.2, < 1.7 |

### 3.5 Node.js 與 Firebase CLI

| 項目 | 版本需求 |
|------|---------|
| Node.js | 20.x（Cloud Functions 執行環境） |
| npm | 9.x 以上 |
| Firebase CLI | 最新版 |
## 4. 依賴安裝

### 4.1 ESP32 Arduino 函式庫

在 Arduino IDE 中，透過「程式庫管理員」(Library Manager) 安裝以下函式庫：

| 函式庫名稱 | 用途 | 什麼時候需要 |
|-----------|------|------|
| ArduinoJson（7.x） | JSON 資料序列化與解析 | 一定要 |
| TinyGPS++ | GPS NMEA 資料解析 | `ENABLE_GPS = 1` |
| SparkFun MAX3010x Pulse and Proximity Sensor Library | MAX30102 心率血氧感測器驅動 | `ENABLE_HEALTH = 1` |
| TensorFlowLite_ESP32 | TFLite Micro 推論引擎（ESP32 專用） | `ENABLE_AI = 1` |

MPU6050、WiFi、HTTPS 都用 ESP32 開發板套件內建的功能，不用另外安裝。Firebase 改用 REST API，不需要 Firebase ESP32 Client 函式庫。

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
| firebase_auth | ^4.16.0 | 匿名登入（照護者身分） |
| cloud_firestore | ^4.14.0 | Cloud Firestore 資料庫操作 |
| firebase_messaging | ^14.7.0 | FCM 推播通知 |
| google_maps_flutter | ^2.5.3 | Google Maps 地圖元件 |
| geolocator | ^13.0.1 | 照護者手機定位（設定圍欄中心用） |
| flutter_local_notifications | ^16.3.0 | 本地端通知 |
| fl_chart | ^0.66.0 | 健康資料圖表繪製 |
| intl | ^0.19.0 | 日期格式化 |
| uuid | ^4.2.1 | UUID 產生 |
| cupertino_icons | ^1.0.6 | iOS 風格圖示 |

### 4.3 Python 套件（AI 模型訓練）

```bash
cd ai_model
pip install -r requirements.txt
```

`requirements.txt` 內容：

```
tensorflow>=2.15,<2.20
numpy>=1.23,<2.2
scikit-learn>=1.2,<1.7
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
   - **Authentication**：啟用「匿名」登入方式（照護者 App 使用）
   - **Realtime Database**：建立資料庫，選擇區域（建議 `asia-southeast1`）
   - **Cloud Firestore**：建立資料庫，選擇與 Realtime Database 同區域
   - **Cloud Messaging**：預設啟用，無需額外設定
4. 在專案設定中取得以下資訊：
   - Firebase Host（格式：`your-project-id.firebaseio.com`）
   - Database Secret（位於專案設定 > 服務帳戶 > 資料庫密碼）
5. Flutter App 的 Firebase 設定檔請依 [`flutter_app/SETUP.md`](flutter_app/SETUP.md) 以 `flutterfire configure` 產生（會建立 `firebase_options.dart` 與 `google-services.json`）。
6. 將 `firebase/.firebaserc` 中的 `your-project-id` 改成自己的 Firebase 專案 ID。

### 5.2 config.h 設定（ESP32）

開啟 `esp32/smart_care_system/config.h`。先看最上面的「功能開關」：

```cpp
#define ENABLE_BUTTON   1   // 緊急按鈕 + 蜂鳴器 + LED
#define ENABLE_HEALTH   0   // MAX30102 心率血氧
#define ENABLE_GPS      0   // NEO-6M GPS 與電子圍欄
#define ENABLE_AI       0   // AI 確認跌倒（需要 TensorFlowLite_ESP32 函式庫）
#define ENABLE_WIFI     0   // WiFi（下面兩項需要它）
#define ENABLE_FIREBASE 0   // 上傳到 Firebase
#define ENABLE_LINE     0   // LINE 推播
```

建議一步一步打開：先全部網路功能關閉，確認序列埠有感測器資料；再開 WiFi、Firebase，最後開 LINE。
網路功能關閉時，原本要上傳和發送的內容會印在序列埠，可以先檢查資料對不對。

用到網路功能時，在同一個資料夾建立 `secrets.h` 寫自己的帳號密碼。`.gitignore` 已排除這個檔案，不會上傳到 GitHub；有寫的項目會優先於 `config.h`：

```cpp
// secrets.h
#define ENABLE_WIFI     1
#define ENABLE_FIREBASE 1

// WiFi 設定（只支援 2.4 GHz）
#define WIFI_SSID "你的WiFi名稱"
#define WIFI_PASSWORD "你的WiFi密碼"

// Firebase 資料庫密鑰
#define FIREBASE_AUTH "你的Firebase資料庫密鑰"

// 配對碼（要和 App 的 ELDER_PAIRING_CODE 相同）
#define PAIRING_CODE "自己設定的配對碼"
```

其他設定留在 `config.h`：

```cpp
// 長者 ID
#define USER_ID "U001"

// Firebase 網域（不要 https:// 也不要結尾的 /）
#define FIREBASE_HOST "your-project-default-rtdb.asia-southeast1.firebasedatabase.app"

// 預設圍欄（開機後還沒從 Firebase 下載到 App 設定的圍欄前使用）
#define GEOFENCE_CENTER_LAT 25.0330    // 緯度
#define GEOFENCE_CENTER_LNG 121.5654   // 經度
#define GEOFENCE_RADIUS_M 500.0        // 半徑（公尺）
```

### 5.3 app_config.dart 設定（Flutter）

開啟 `flutter_app/lib/config/app_config.dart`，填入 Google Maps API 金鑰、長者 ID 和配對碼（`ELDER_ID`、`ELDER_PAIRING_CODE` 要和裝置的 `USER_ID`、`PAIRING_CODE` 相同）：

```dart
static const String ELDER_ID = 'U001';
static const String ELDER_PAIRING_CODE = '自己設定的配對碼';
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

### 5.5 LINE Messaging API 設定

1. 前往 [LINE Developers](https://developers.line.biz/)，以 LINE 帳號登入並建立 Provider
2. 建立 **Messaging API** Channel（會同時建立一個 LINE 官方帳號）
3. 在 Channel 的「Messaging API」分頁發行 **Channel access token（long-lived）**，填入 `config.h` 的 `LINE_CHANNEL_ACCESS_TOKEN`
4. 請家屬以 LINE 加入該官方帳號為好友；接收者的 User ID 可在「Basic settings」查看，或透過 Webhook 取得
5. 將接收者的 User ID（或群組 ID）填入 `config.h` 的 `LINE_TARGET_ID`

### 5.6 Firebase 安全規則部署

初始化 Firebase 專案目錄並部署規則：

```bash
cd firebase
# firebase.json 已設定好規則、索引與 Functions 路徑，不需再執行 firebase init

# 部署 Realtime Database 規則
firebase deploy --only database

# 部署 Firestore 規則與索引
firebase deploy --only firestore

# 部署 Cloud Functions
cd cloud_functions
npm install
cd ..
firebase deploy --only functions
```

部署前請確認 `database.rules.json`、`firestore.rules` 與 `firestore.indexes.json` 符合需求。
## 6. 開啟流程

請依照以下順序啟動系統，確保每一步驟成功後再進行下一步。

### 步驟 1：Firebase 設定與部署

```bash
# 1.1 登入 Firebase
firebase login

# 1.2 進入 firebase/ 目錄（firebase.json 已設定好，不需 firebase init）
cd firebase

# 1.3 部署安全規則與索引
firebase deploy --only database
firebase deploy --only firestore

# 1.4 部署 Cloud Functions
cd cloud_functions
npm install
cd ..
firebase deploy --only functions
```

部署完成後，至 Firebase Console 確認：
- Realtime Database 規則已更新
- Firestore 規則已更新
- Cloud Functions 已上線（應可看到 `onHealthDataCreate`、`onLocationWrite`、`onFallEventCreate`、`scheduledReminderCheck`、`manualHealthCheck`、`onGeofenceWrite`、`onBindRequestCreate`）

### 步驟 2：AI 模型訓練與匯出

repo 已附上訓練好的模型（`esp32/smart_care_system/fall_detection_model.h`），不重新訓練可以跳過這一步。

訓練資料使用公開資料集 **SisFall**（Sucerquia et al., 2017）：38 位受試者（23 位年輕人、15 位 60 歲以上長者），裝置綁在腰上，共 4505 筆跌倒與日常動作試驗。資料集不放在 repo 裡，請自行下載解壓縮。

```bash
# 2.1 進入 AI 模型目錄
cd ai_model

# 2.2 建立虛擬環境（建議）
python -m venv venv
source venv/bin/activate    # Windows: venv\Scripts\activate

# 2.3 安裝依賴
pip install -r requirements.txt

# 2.4 執行訓練腳本（--data 指向含 SA01、SE01… 子資料夾的 SisFall 資料夾）
python train_fall_detection.py --data /path/to/SisFall_dataset
```

訓練完成後，確認產生以下檔案：

| 檔案 | 說明 |
|------|------|
| `fall_detection_model.keras` | Keras 模型 |
| `fall_detection.tflite` | TFLite 模型（float32） |
| `fall_detection_model.h` | C 標頭檔（ESP32 用） |
| `scaler_params.npz` | 資料標準化參數 |
| `metrics.json` | 測試結果（偵測率、誤報率） |

```bash
# 2.5 訓練腳本會直接輸出 ESP32 標頭檔：
#     ../esp32/smart_care_system/fall_detection_model.h
# 若只想重新轉換既有模型，可執行：
python convert_to_header.py
```

### 步驟 3：ESP32 韌體編譯與上傳

1. 開啟 Arduino IDE
2. 前往 **檔案 > 開啟**，選擇 `esp32/smart_care_system/smart_care_system.ino`
3. 確認 `config.h` 中所有設定值已填寫完畢（參考第 5.2 節）
4. 前往 **工具**，設定：
   - 開發板：`ESP32 Dev Module`
   - Upload Speed：`921600`
   - Flash Size：`4MB (32Mb)`
   - Partition Scheme：`Huge APP (3MB No OTA/1MB SPIFFS)`（實測：預設設定約 316 KB、開 AI 約 650 KB、所有功能全開約 1.29 MB，已接近預設分割區的 1.25 MB 上限）
   - Port：選擇 ESP32 連接的序列埠
5. 點選 **上傳** 按鈕
6. 上傳成功後，開啟序列埠監控器（鮑率 115200），應該會看到 `智慧長照系統 v2.0  使用者 U001`，最後出現 `[系統] 初始化完成`，之後每秒印一行 `[感測] 加速度 …`

### 步驟 4：Flutter APP 建置與安裝

```bash
# 4.1 進入 Flutter 專案目錄
cd flutter_app

# 4.2 安裝依賴
flutter pub get

# 4.3 首次建置請先依 SETUP.md 產生 android/、ios/ 與 firebase_options.dart
flutter create . --org com.example.eldercare --platforms=android,ios
flutterfire configure

# 4.4 確認環境
flutter doctor

# 4.5 建置 Android APK
flutter build apk --release

# 4.6 或直接執行於連接的裝置
flutter run
```

確認 APP 啟動後可看到首頁畫面，並於日誌中確認 Firebase 初始化成功。

### 步驟 5：系統整合測試

1. 確認 ESP32 已開機並連上 WiFi（序列埠顯示 `[WiFi] 連線成功，IP: ...`）
2. 確認 GPS 模組已定位（序列埠顯示經緯度與衛星數）
3. 開啟 Flutter APP，前往地圖頁面，確認可看到裝置位置
4. 前往健康頁面，確認心率與血氧數據正常顯示
5. 確認 Firebase Console 中 Realtime Database 有資料寫入

### 步驟 6：驗證端對端資料流

完整資料流驗證：

```
ESP32 感測器 --> WiFi --> Firebase Realtime DB --> Cloud Functions --> FCM 推播 --> Flutter APP
        |
        +--> LINE Messaging API（跌倒、健康異常即時通知）
```

1. 模擬跌倒動作，確認 LINE 收到跌倒警報通知
2. 確認 APP 的警報歷史頁面出現新紀錄
3. 將裝置帶離圍欄範圍，確認收到越界警報
4. 在 Firebase Console 確認 Firestore 的 `alerts` 集合有對應紀錄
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
  firebase functions:delete onHealthDataCreate
  firebase functions:delete onLocationWrite
  firebase functions:delete onFallEventCreate
  firebase functions:delete scheduledReminderCheck
  firebase functions:delete manualHealthCheck
  firebase functions:delete onGeofenceWrite
  firebase functions:delete onBindRequestCreate
  ```
- **注意**：刪除函式後需重新部署才能恢復功能。

### 7.3 Flutter APP 行為

- APP 退至背景後仍可接收 FCM 推播通知（依裝置系統設定而定）
- 完全關閉 APP 不影響 ESP32 與 Firebase 之間的資料同步
- 再次開啟 APP 時會自動載入最新資料

### 7.4 Cloud Functions

- Cloud Functions 為事件驅動型服務，無需手動啟停
- `scheduledReminderCheck` 為定時排程，每 5 分鐘執行一次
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
| WiFi 斷線重連 | 暫時關閉路由器後重新開啟 | 自動重連（每 30 秒重試一次） |
| Firebase 寫入 | Firebase Console 檢查 Realtime Database | `/users/U001/` 下有即時資料更新 |
| Firebase 連線失敗恢復 | 模擬網路中斷後恢復 | 恢復後自動重新同步 |

### 8.3 GPS 定位精度測試

1. 在已知座標的位置（如 Google Maps 標記點）開機
2. 等待定位完成後，比對序列埠輸出的經緯度與已知座標
3. 誤差應在 5-10 公尺以內（開闊環境）
4. 室內環境可能無法定位，屬正常現象

### 8.4 跌倒偵測準確度測試

**SisFall 離線測試結果**（`ai_model/metrics.json`）：依受試者切分，測試用的 8 位受試者（3 位年輕人、5 位長者）沒有參與訓練。

| 方法 | 跌倒偵測率 | 日常動作誤報率 |
|------|-----------|---------------|
| 只用閾值（`ENABLE_AI = 0`） | — | 23.1%（532 次中 123 次） |
| 閾值 + AI（`ENABLE_AI = 1`，信心門檻 0.7） | 94.7%（225 次中 213 次） | 2.1%（532 次中 11 次） |

- 漏掉的 12 次跌倒中，5 次撞擊未達 2.5g 觸發閾值，7 次被模型判為非跌倒
- 測試集的 225 次跌倒全部來自 3 位年輕受試者：SisFall 的 15 位長者中只有 SE06（柔道專家）做了跌倒動作，其他長者只做日常動作，所以長者資料在測試中只用來算誤報率
- 這是 SisFall 感測器（ADXL345 + ITG3200）上的結果；換成 MPU6050 實際配戴時要另外實測，配戴時 MPU6050 的 Z 軸朝上、固定在腰部

**實機測試**（安全環境下，跌倒動作請在床墊或厚軟墊上進行）：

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

1. 在 App 的電子圍欄頁新增一個半徑較小的圍欄（如 50 公尺）
2. 確認 Realtime Database 出現 `/users/U001/geofences`，1 分鐘內序列埠顯示「已套用 App 的圍欄設定」
3. 將裝置帶離圍欄中心超過設定半徑
4. 確認序列埠顯示越界訊息、LINE 收到越界通知
5. 確認 Firestore `alerts` 出現 `geofenceExit` 紀錄、App 收到推播

### 8.8 用藥提醒測試

1. 在 App 的提醒頁新增一筆提醒，時間設在幾分鐘後（也可以直接在 Firestore `reminders` 新增文件，欄位見 `firebase/database_structure.json`）
2. 等排程執行（每 5 分鐘檢查一次），確認手機收到推播
3. 確認該筆 `reminders` 文件多了 `lastNotifiedAt` 欄位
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
| 安全規則阻擋 | ESP32 使用 Database Secret 連線會略過規則；若仍被拒，請確認 `FIREBASE_AUTH` 是否為正確的資料庫密碼（不要為了測試而開放規則） |
| 專案未建立 Realtime Database | 至 Firebase Console 確認已建立 Realtime Database |

### 9.4 LINE 通知發送失敗

| 可能原因 | 解決方式 |
|---------|---------|
| Channel access token 無效（HTTP 401） | 至 LINE Developers Console 重新發行 long-lived token，更新 `LINE_CHANNEL_ACCESS_TOKEN` |
| 接收者 ID 錯誤或未加好友（HTTP 400） | 確認 `LINE_TARGET_ID` 正確，且家屬已將官方帳號加為好友 |
| 網路連線問題 | 確認 ESP32 可存取 `api.line.me`（port 443） |
| 免費訊息額度用完（HTTP 429） | Messaging API 免費方案每月有則數上限，請至 LINE Official Account Manager 查看用量 |

### 9.5 Flutter 建置錯誤

| 錯誤訊息 | 解決方式 |
|---------|---------|
| `google-services.json` 找不到 | 從 Firebase Console 下載並放入 `android/app/` 目錄 |
| Gradle 建置失敗 | 執行 `flutter clean && flutter pub get`，確認 Android SDK 版本 |
| Google Maps 顯示灰色 | 確認 API 金鑰已填入且帳單帳戶已啟用 |
| `Dart SDK version` 不符 | 執行 `flutter upgrade` 升級至 3.22.0 以上 |
| iOS 建置失敗 | 執行 `cd ios && pod install`，確認 Xcode 版本 |

### 9.6 AI 模型準確度不佳

| 可能原因 | 解決方式 |
|---------|---------|
| 訓練資料（SisFall，ADXL345＋ITG3200）和 MPU6050 有差異 | 用實機收集的跌倒與日常動作資料微調 |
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

## 11. 授權與聯絡

### 授權條款

本專案為 2026 智慧醫護創新科技全國應用大賽參賽作品，著作權歸開發團隊所有（All rights reserved）。歡迎閱讀與學習參考；如需轉載或使用於其他用途，請先透過 Issue 與我們聯繫。

### 聯絡方式

- 專案維護者：[@lin20060331-png](https://github.com/lin20060331-png)
- 問題回報：請透過本儲存庫的 [Issues](https://github.com/lin20060331-png/smart-elderly-care-system/issues) 提交
