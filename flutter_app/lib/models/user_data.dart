/// 資料模型定義 - 使用者、健康、位置、提醒、警報等
///
/// 欄位名稱即為 Firestore 資料契約，Cloud Functions 寫入時必須使用相同名稱。
library;

import 'package:cloud_firestore/cloud_firestore.dart';

import '../config/app_config.dart';

// ==================== 安全解析輔助函式 ====================
// Firestore 文件可能缺欄位或型別不符（例如 int / double 混用），
// 以下函式確保解析失敗時回傳預設值而不是讓整個畫面崩潰。

Map<String, dynamic> _dataOf(DocumentSnapshot doc) {
  final raw = doc.data();
  if (raw is Map<String, dynamic>) return raw;
  return <String, dynamic>{};
}

String _asString(dynamic v, [String fallback = '']) {
  if (v == null) return fallback;
  return v.toString();
}

int _asInt(dynamic v, [int fallback = 0]) {
  if (v is num) return v.toInt();
  if (v is String) return int.tryParse(v) ?? fallback;
  return fallback;
}

double _asDouble(dynamic v, [double fallback = 0]) {
  if (v is num) return v.toDouble();
  if (v is String) return double.tryParse(v) ?? fallback;
  return fallback;
}

double? _asNullableDouble(dynamic v) {
  if (v is num) return v.toDouble();
  if (v is String) return double.tryParse(v);
  return null;
}

bool _asBool(dynamic v, [bool fallback = false]) {
  if (v is bool) return v;
  return fallback;
}

/// 支援 Timestamp、DateTime 與 epoch 毫秒數；無法解析時回傳 null
DateTime? _asDateTime(dynamic v) {
  if (v is Timestamp) return v.toDate();
  if (v is DateTime) return v;
  if (v is num) return DateTime.fromMillisecondsSinceEpoch(v.toInt());
  if (v is String) return DateTime.tryParse(v);
  return null;
}

// ==================== 使用者資料模型 ====================

class UserData {
  final String uid;
  final String name;
  final int age;
  final String phone;
  final String emergencyContact;
  final String emergencyPhone;
  final String? avatarUrl;
  final DateTime createdAt;

  UserData({
    required this.uid,
    required this.name,
    required this.age,
    required this.phone,
    required this.emergencyContact,
    required this.emergencyPhone,
    this.avatarUrl,
    DateTime? createdAt,
  }) : createdAt = createdAt ?? DateTime.now();

  /// 從 Firestore 文件建立物件
  factory UserData.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    return UserData(
      uid: doc.id,
      name: _asString(data['name']),
      age: _asInt(data['age']),
      phone: _asString(data['phone']),
      emergencyContact: _asString(data['emergencyContact']),
      emergencyPhone: _asString(data['emergencyPhone']),
      avatarUrl: data['avatarUrl'] as String?,
      createdAt: _asDateTime(data['createdAt']),
    );
  }

  /// 轉換為可寫入 Firestore 的 Map
  Map<String, dynamic> toFirestore() {
    return {
      'name': name,
      'age': age,
      'phone': phone,
      'emergencyContact': emergencyContact,
      'emergencyPhone': emergencyPhone,
      'avatarUrl': avatarUrl,
      'createdAt': Timestamp.fromDate(createdAt),
    };
  }
}

// ==================== 健康資料模型 ====================

class HealthData {
  final String id;
  final String userId;
  final int heartRate;
  final double spO2;
  final int steps;
  final double sleepHours;
  final double temperature;
  final DateTime recordedAt;

  HealthData({
    required this.id,
    required this.userId,
    required this.heartRate,
    required this.spO2,
    required this.steps,
    required this.sleepHours,
    this.temperature = 36.5,
    DateTime? recordedAt,
  }) : recordedAt = recordedAt ?? DateTime.now();

  /// 判斷心率是否異常（閾值見 AppConfig）
  bool get isHeartRateAbnormal =>
      heartRate < AppConfig.HEART_RATE_MIN ||
      heartRate > AppConfig.HEART_RATE_MAX;

  /// 判斷血氧是否異常（閾值見 AppConfig）
  bool get isSpO2Abnormal => spO2 < AppConfig.SPO2_MIN;

  factory HealthData.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    return HealthData(
      id: doc.id,
      userId: _asString(data['userId']),
      heartRate: _asInt(data['heartRate']),
      spO2: _asDouble(data['spO2']),
      steps: _asInt(data['steps']),
      sleepHours: _asDouble(data['sleepHours']),
      temperature: _asDouble(data['temperature'], 36.5),
      recordedAt: _asDateTime(data['recordedAt']),
    );
  }

  Map<String, dynamic> toFirestore() {
    return {
      'userId': userId,
      'heartRate': heartRate,
      'spO2': spO2,
      'steps': steps,
      'sleepHours': sleepHours,
      'temperature': temperature,
      'recordedAt': Timestamp.fromDate(recordedAt),
    };
  }
}

// ==================== 位置資料模型 ====================

class LocationData {
  final String id;
  final String userId;
  final double latitude;
  final double longitude;
  final double? accuracy;
  final double? speed;
  final DateTime timestamp;

  LocationData({
    required this.id,
    required this.userId,
    required this.latitude,
    required this.longitude,
    this.accuracy,
    this.speed,
    DateTime? timestamp,
  }) : timestamp = timestamp ?? DateTime.now();

  factory LocationData.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    return LocationData(
      id: doc.id,
      userId: _asString(data['userId']),
      latitude: _asDouble(data['latitude']),
      longitude: _asDouble(data['longitude']),
      accuracy: _asNullableDouble(data['accuracy']),
      speed: _asNullableDouble(data['speed']),
      timestamp: _asDateTime(data['timestamp']),
    );
  }

  Map<String, dynamic> toFirestore() {
    return {
      'userId': userId,
      'latitude': latitude,
      'longitude': longitude,
      'accuracy': accuracy,
      'speed': speed,
      'timestamp': Timestamp.fromDate(timestamp),
    };
  }
}

// ==================== 地理圍欄模型 ====================

class GeofenceData {
  final String id;
  final String userId;
  final String name;
  final double centerLatitude;
  final double centerLongitude;
  final double radiusMeters;
  final bool isActive;
  final DateTime createdAt;

  GeofenceData({
    required this.id,
    required this.userId,
    required this.name,
    required this.centerLatitude,
    required this.centerLongitude,
    required this.radiusMeters,
    this.isActive = true,
    DateTime? createdAt,
  }) : createdAt = createdAt ?? DateTime.now();

  factory GeofenceData.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    return GeofenceData(
      id: doc.id,
      userId: _asString(data['userId']),
      name: _asString(data['name']),
      centerLatitude: _asDouble(data['centerLatitude']),
      centerLongitude: _asDouble(data['centerLongitude']),
      radiusMeters: _asDouble(
          data['radiusMeters'], AppConfig.DEFAULT_GEOFENCE_RADIUS),
      isActive: _asBool(data['isActive'], true),
      createdAt: _asDateTime(data['createdAt']),
    );
  }

  Map<String, dynamic> toFirestore() {
    return {
      'userId': userId,
      'name': name,
      'centerLatitude': centerLatitude,
      'centerLongitude': centerLongitude,
      'radiusMeters': radiusMeters,
      'isActive': isActive,
      'createdAt': Timestamp.fromDate(createdAt),
    };
  }

  /// 複製並修改部分欄位
  GeofenceData copyWith({
    String? name,
    double? centerLatitude,
    double? centerLongitude,
    double? radiusMeters,
    bool? isActive,
  }) {
    return GeofenceData(
      id: id,
      userId: userId,
      name: name ?? this.name,
      centerLatitude: centerLatitude ?? this.centerLatitude,
      centerLongitude: centerLongitude ?? this.centerLongitude,
      radiusMeters: radiusMeters ?? this.radiusMeters,
      isActive: isActive ?? this.isActive,
      createdAt: createdAt,
    );
  }
}

// ==================== 提醒模型 ====================

enum ReminderType { medication, schedule, checkup, other }

class Reminder {
  final String id;
  final String userId;
  final String title;
  final String description;
  final ReminderType type;
  final DateTime scheduledTime;
  final bool isRecurring;
  final String? recurringPattern; // daily, weekly, monthly
  final bool isCompleted;
  final DateTime createdAt;

  Reminder({
    required this.id,
    required this.userId,
    required this.title,
    required this.description,
    required this.type,
    required this.scheduledTime,
    this.isRecurring = false,
    this.recurringPattern,
    this.isCompleted = false,
    DateTime? createdAt,
  }) : createdAt = createdAt ?? DateTime.now();

  factory Reminder.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    return Reminder(
      id: doc.id,
      userId: _asString(data['userId']),
      title: _asString(data['title']),
      description: _asString(data['description']),
      type: ReminderType.values.firstWhere(
        (e) => e.name == data['type'],
        orElse: () => ReminderType.other,
      ),
      scheduledTime: _asDateTime(data['scheduledTime']) ?? DateTime.now(),
      isRecurring: _asBool(data['isRecurring']),
      recurringPattern: data['recurringPattern'] as String?,
      isCompleted: _asBool(data['isCompleted']),
      createdAt: _asDateTime(data['createdAt']),
    );
  }

  Map<String, dynamic> toFirestore() {
    return {
      'userId': userId,
      'title': title,
      'description': description,
      'type': type.name,
      'scheduledTime': Timestamp.fromDate(scheduledTime),
      'isRecurring': isRecurring,
      'recurringPattern': recurringPattern,
      'isCompleted': isCompleted,
      'createdAt': Timestamp.fromDate(createdAt),
    };
  }

  Reminder copyWith({bool? isCompleted}) {
    return Reminder(
      id: id,
      userId: userId,
      title: title,
      description: description,
      type: type,
      scheduledTime: scheduledTime,
      isRecurring: isRecurring,
      recurringPattern: recurringPattern,
      isCompleted: isCompleted ?? this.isCompleted,
      createdAt: createdAt,
    );
  }
}

// ==================== 警報模型 ====================

/// Firestore `alerts.type` 的合法值；未知值一律視為 other
enum AlertType { fall, geofenceExit, abnormalHeartRate, lowSpO2, sos, other }

/// Firestore `alerts.severity` 的合法值；未知值一律視為 medium
enum AlertSeverity { low, medium, high, critical }

class AlertRecord {
  final String id;
  final String userId;
  final AlertType type;
  final AlertSeverity severity;
  final String title;
  final String message;
  final double? latitude;
  final double? longitude;
  final bool isRead;
  final bool isResolved;
  final DateTime createdAt;

  AlertRecord({
    required this.id,
    required this.userId,
    required this.type,
    required this.severity,
    required this.title,
    required this.message,
    this.latitude,
    this.longitude,
    this.isRead = false,
    this.isResolved = false,
    DateTime? createdAt,
  }) : createdAt = createdAt ?? DateTime.now();

  /// 從 Firestore 解析警報；缺欄位或未知列舉值皆有預設值，不會拋出例外
  factory AlertRecord.fromFirestore(DocumentSnapshot doc) {
    final data = _dataOf(doc);
    final typeName = _asString(data['type']);
    final severityName = _asString(data['severity']);
    return AlertRecord(
      id: doc.id,
      userId: _asString(data['userId']),
      type: AlertType.values.firstWhere(
        (e) => e.name == typeName,
        orElse: () => AlertType.other,
      ),
      severity: AlertSeverity.values.firstWhere(
        (e) => e.name == severityName,
        orElse: () => AlertSeverity.medium,
      ),
      title: _asString(data['title'], '警報'),
      message: _asString(data['message']),
      latitude: _asNullableDouble(data['latitude']),
      longitude: _asNullableDouble(data['longitude']),
      isRead: _asBool(data['isRead']),
      isResolved: _asBool(data['isResolved']),
      // createdAt 缺漏時退回 timestamp 欄位，再退回目前時間
      createdAt:
          _asDateTime(data['createdAt']) ?? _asDateTime(data['timestamp']),
    );
  }

  Map<String, dynamic> toFirestore() {
    return {
      'userId': userId,
      'type': type.name,
      'severity': severity.name,
      'title': title,
      'message': message,
      'latitude': latitude,
      'longitude': longitude,
      'isRead': isRead,
      'isResolved': isResolved,
      'createdAt': Timestamp.fromDate(createdAt),
    };
  }

  AlertRecord copyWith({bool? isRead, bool? isResolved}) {
    return AlertRecord(
      id: id,
      userId: userId,
      type: type,
      severity: severity,
      title: title,
      message: message,
      latitude: latitude,
      longitude: longitude,
      isRead: isRead ?? this.isRead,
      isResolved: isResolved ?? this.isResolved,
      createdAt: createdAt,
    );
  }
}
