/// 應用程式常數與全域設定
library;

// ignore_for_file: constant_identifier_names

class AppConfig {
  AppConfig._();

  // ==================== 應用程式基本資訊 ====================
  static const String APP_NAME = '智慧長者照護系統';
  static const String APP_VERSION = '1.0.0';

  // ==================== 長者識別 ====================
  /// 受照護長者 ID，需與 ESP32 config.h 的 USER_ID 一致
  static const String ELDER_ID = 'U001';

  // ==================== Google Maps API ====================
  /// 實際金鑰需設定在 AndroidManifest.xml / AppDelegate.swift（見 SETUP.md）
  static const String GOOGLE_MAPS_API_KEY = 'YOUR_GOOGLE_MAPS_API_KEY';

  // ==================== Firestore 集合名稱 ====================
  static const String COLLECTION_USERS = 'users';
  static const String COLLECTION_HEALTH = 'health_records';
  static const String COLLECTION_LOCATIONS = 'locations';
  static const String COLLECTION_GEOFENCES = 'geofences';
  static const String COLLECTION_REMINDERS = 'reminders';
  static const String COLLECTION_ALERTS = 'alerts';
  static const String COLLECTION_CAREGIVERS = 'caregivers';

  // ==================== 地理圍欄預設值 ====================
  /// 預設圍欄半徑（公尺）
  static const double DEFAULT_GEOFENCE_RADIUS = 500.0;

  /// 最大圍欄半徑（公尺）
  static const double MAX_GEOFENCE_RADIUS = 5000.0;

  /// 最小圍欄半徑（公尺）
  static const double MIN_GEOFENCE_RADIUS = 50.0;

  // ==================== 健康資料閾值（與 ESP32、Cloud Functions 一致） ====================
  /// 心率正常範圍 50–120 bpm，超出即視為異常
  static const int HEART_RATE_MIN = 50;
  static const int HEART_RATE_MAX = 120;

  /// 血氧低於 90% 視為異常
  static const double SPO2_MIN = 90.0;

  /// 每日建議步數
  static const int DAILY_STEP_GOAL = 6000;

  // ==================== 通知頻道 ====================
  static const String NOTIFICATION_CHANNEL_ALERT = 'alert_channel';
  static const String NOTIFICATION_CHANNEL_REMINDER = 'reminder_channel';
  static const String NOTIFICATION_CHANNEL_HEALTH = 'health_channel';

  // ==================== 主題色彩 ====================
  static const int PRIMARY_COLOR = 0xFF4CAF50;
  static const int SECONDARY_COLOR = 0xFF2196F3;
  static const int ALERT_COLOR = 0xFFFF5252;
  static const int WARNING_COLOR = 0xFFFF9800;
}
