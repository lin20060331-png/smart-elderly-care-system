# 照護者 App 建置說明

本目錄只包含 `lib/` 原始碼與 `pubspec.yaml`，**沒有** `android/`、`ios/` 平台專案，
也**沒有** `lib/firebase_options.dart`。請依下列步驟產生後再執行。

## 1. 環境需求

- Flutter 3.22 以上（Dart 3.3 以上）
- Firebase CLI：`npm install -g firebase-tools`，並執行 `firebase login`
- FlutterFire CLI：`dart pub global activate flutterfire_cli`

## 2. 產生 Android / iOS 平台專案

在 `flutter_app/` 目錄下執行：

```bash
flutter create . --org com.example.eldercare --platforms=android,ios
flutter pub get
```

`flutter create .` 只會補上缺少的平台檔案，不會覆寫既有的 `lib/` 程式碼
（若它產生了 `test/widget_test.dart` 範例且無法編譯，可直接刪除）。

## 3. 連結 Firebase 專案（產生 firebase_options.dart）

```bash
flutterfire configure
```

選擇與 Cloud Functions、ESP32 相同的 Firebase 專案，並勾選 Android 與 iOS。
完成後會自動產生 `lib/firebase_options.dart`，以及
`android/app/google-services.json`、`ios/Runner/GoogleService-Info.plist`。
`main.dart` 透過 `DefaultFirebaseOptions.currentPlatform` 使用此檔案，**請勿手動編寫**。

## 4. Firebase 主控台設定

1. **Authentication → 登入方式 → 啟用「匿名」**。
   App 啟動時會以匿名方式登入，寫入 `caregivers/{uid}`（`fcmToken`、`updatedAt`），
   再建立 `bindRequests/{uid}` 送出長者 ID 和配對碼。Cloud Functions `onBindRequestCreate`
   比對裝置登記的配對碼，正確才把長者加進 `elderIds`。未啟用匿名登入時 App 無法讀取任何資料。
   綁定結果顯示在設定頁的「長者綁定」，失敗可以按「重試」。
2. 部署 Firestore 安全規則與索引（在 `firebase/` 目錄）：
   `firebase deploy --only firestore:rules,firestore:indexes`
3. **Cloud Messaging**：iOS 需在 Firebase 主控台上傳 APNs 金鑰才能收到推播。

長者 ID 和配對碼定義在 `lib/config/app_config.dart` 的 `AppConfig.ELDER_ID`（預設 `U001`）、
`AppConfig.ELDER_PAIRING_CODE`，必須與 ESP32 `config.h` 的 `USER_ID`、`PAIRING_CODE` 一致。
裝置要先開機連上 Firebase 一次（登記配對碼），App 才綁定得了。

## 5. Google Maps API 金鑰

於 Google Cloud Console 啟用「Maps SDK for Android」與「Maps SDK for iOS」並建立 API 金鑰。

**Android**：`android/app/src/main/AndroidManifest.xml` 的 `<application>` 內加入：

```xml
<meta-data
    android:name="com.google.android.geo.API_KEY"
    android:value="你的_API_金鑰"/>
```

**iOS**：`ios/Runner/AppDelegate.swift`：

```swift
import GoogleMaps
// 在 application(_:didFinishLaunchingWithOptions:) 中、GeneratedPluginRegistrant 之前加入：
GMSServices.provideAPIKey("你的_API_金鑰")
```

請勿將真實金鑰提交到公開的版本庫。

## 6. Android 權限

在 `android/app/src/main/AndroidManifest.xml` 的 `<manifest>` 內（`<application>` 之前）加入：

```xml
<uses-permission android:name="android.permission.INTERNET"/>
<!-- 本機定位：僅用於地圖「我的位置」與以本機位置設定圍欄中心 -->
<uses-permission android:name="android.permission.ACCESS_FINE_LOCATION"/>
<uses-permission android:name="android.permission.ACCESS_COARSE_LOCATION"/>
<!-- Android 13 以上顯示通知需要此權限 -->
<uses-permission android:name="android.permission.POST_NOTIFICATIONS"/>
```

另外請確認 `android/app/build.gradle` 中 `minSdkVersion` 至少為 23（Firebase 與 Google Maps 需求），
若 `flutter_local_notifications` 建置時要求 core library desugaring，請依其說明啟用。

## 7. iOS 權限

在 `ios/Runner/Info.plist` 加入：

```xml
<key>NSLocationWhenInUseUsageDescription</key>
<string>用於在地圖上顯示您的位置，以及以目前位置設定安全圍欄中心</string>
```

並在 Xcode 的 Signing & Capabilities 加入「Push Notifications」與
「Background Modes → Remote notifications」。

## 8. 執行

```bash
flutter run
```

## 資料來源說明

- 健康資料（`health_records`）與長者位置（`locations`）由 ESP32 上傳至 Realtime Database，
  再由 Cloud Functions 寫入 Firestore；App **只讀取**，不會寫入。
- App 只管理 `geofences` 文件；Cloud Functions 依 ESP32 的 GPS 位置判斷越界並推播，同時把啟用中的圍欄同步到 RTDB 給 ESP32 下載（裝置端用來發 LINE 通知）。
- 警報（`alerts`）由 Cloud Functions 建立並推播；App 可建立手動緊急求助（SOS），
  並只能更新 `isRead` / `isResolved`。
