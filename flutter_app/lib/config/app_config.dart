/// 应用常量与全局配置
library;

class AppConfig {
  AppConfig._();

  // ==================== 应用基本信息 ====================
  static const String APP_NAME = '智慧养老护理';
  static const String APP_VERSION = '1.0.0';

  // ==================== Google Maps API ====================
  static const String GOOGLE_MAPS_API_KEY = 'YOUR_GOOGLE_MAPS_API_KEY';

  // ==================== Firebase 集合名称 ====================
  static const String COLLECTION_USERS = 'users';
  static const String COLLECTION_HEALTH = 'health_records';
  static const String COLLECTION_LOCATIONS = 'locations';
  static const String COLLECTION_GEOFENCES = 'geofences';
  static const String COLLECTION_REMINDERS = 'reminders';
  static const String COLLECTION_ALERTS = 'alerts';

  // ==================== 地理围栏默认配置 ====================
  /// 默认围栏半径（米）
  static const double DEFAULT_GEOFENCE_RADIUS = 500.0;

  /// 最大围栏半径（米）
  static const double MAX_GEOFENCE_RADIUS = 5000.0;

  /// 最小围栏半径（米）
  static const double MIN_GEOFENCE_RADIUS = 50.0;

  // ==================== 健康数据阈值 ====================
  /// 心率正常范围
  static const int HEART_RATE_MIN = 60;
  static const int HEART_RATE_MAX = 100;

  /// 血氧正常最低值
  static const double SPO2_MIN = 95.0;

  /// 每日推荐步数
  static const int DAILY_STEP_GOAL = 6000;

  // ==================== 定位配置 ====================
  /// 定位更新间隔（秒）
  static const int LOCATION_UPDATE_INTERVAL = 30;

  /// 定位精度（米）
  static const int LOCATION_ACCURACY = 10;

  // ==================== 通知渠道 ====================
  static const String NOTIFICATION_CHANNEL_ALERT = 'alert_channel';
  static const String NOTIFICATION_CHANNEL_REMINDER = 'reminder_channel';
  static const String NOTIFICATION_CHANNEL_HEALTH = 'health_channel';

  // ==================== 主题色彩 ====================
  static const int PRIMARY_COLOR = 0xFF4CAF50;
  static const int SECONDARY_COLOR = 0xFF2196F3;
  static const int ALERT_COLOR = 0xFFFF5252;
  static const int WARNING_COLOR = 0xFFFF9800;
}
