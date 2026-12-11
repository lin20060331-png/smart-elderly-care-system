/// 数据模型定义 - 用户、健康、位置、提醒、警报等
library;

import 'package:cloud_firestore/cloud_firestore.dart';

// ==================== 用户数据模型 ====================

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

  /// 从 Firestore 文档构建对象
  factory UserData.fromFirestore(DocumentSnapshot doc) {
    final data = doc.data() as Map<String, dynamic>;
    return UserData(
      uid: doc.id,
      name: data['name'] ?? '',
      age: data['age'] ?? 0,
      phone: data['phone'] ?? '',
      emergencyContact: data['emergencyContact'] ?? '',
      emergencyPhone: data['emergencyPhone'] ?? '',
      avatarUrl: data['avatarUrl'],
      createdAt: (data['createdAt'] as Timestamp?)?.toDate() ?? DateTime.now(),
    );
  }

  /// 转换为 Firestore 可存储的 Map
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

// ==================== 健康数据模型 ====================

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

  /// 判断心率是否异常
  bool get isHeartRateAbnormal => heartRate < 60 || heartRate > 100;

  /// 判断血氧是否异常
  bool get isSpO2Abnormal => spO2 < 95.0;

  factory HealthData.fromFirestore(DocumentSnapshot doc) {
    final data = doc.data() as Map<String, dynamic>;
    return HealthData(
      id: doc.id,
      userId: data['userId'] ?? '',
      heartRate: data['heartRate'] ?? 0,
      spO2: (data['spO2'] ?? 0).toDouble(),
      steps: data['steps'] ?? 0,
      sleepHours: (data['sleepHours'] ?? 0).toDouble(),
      temperature: (data['temperature'] ?? 36.5).toDouble(),
      recordedAt:
          (data['recordedAt'] as Timestamp?)?.toDate() ?? DateTime.now(),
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

// ==================== 位置数据模型 ====================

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
    final data = doc.data() as Map<String, dynamic>;
    return LocationData(
      id: doc.id,
      userId: data['userId'] ?? '',
      latitude: (data['latitude'] ?? 0).toDouble(),
      longitude: (data['longitude'] ?? 0).toDouble(),
      accuracy: data['accuracy']?.toDouble(),
      speed: data['speed']?.toDouble(),
      timestamp:
          (data['timestamp'] as Timestamp?)?.toDate() ?? DateTime.now(),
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

// ==================== 地理围栏模型 ====================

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
    final data = doc.data() as Map<String, dynamic>;
    return GeofenceData(
      id: doc.id,
      userId: data['userId'] ?? '',
      name: data['name'] ?? '',
      centerLatitude: (data['centerLatitude'] ?? 0).toDouble(),
      centerLongitude: (data['centerLongitude'] ?? 0).toDouble(),
      radiusMeters: (data['radiusMeters'] ?? 500).toDouble(),
      isActive: data['isActive'] ?? true,
      createdAt:
          (data['createdAt'] as Timestamp?)?.toDate() ?? DateTime.now(),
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

  /// 复制并修改部分字段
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
    final data = doc.data() as Map<String, dynamic>;
    return Reminder(
      id: doc.id,
      userId: data['userId'] ?? '',
      title: data['title'] ?? '',
      description: data['description'] ?? '',
      type: ReminderType.values.firstWhere(
        (e) => e.name == data['type'],
        orElse: () => ReminderType.other,
      ),
      scheduledTime:
          (data['scheduledTime'] as Timestamp?)?.toDate() ?? DateTime.now(),
      isRecurring: data['isRecurring'] ?? false,
      recurringPattern: data['recurringPattern'],
      isCompleted: data['isCompleted'] ?? false,
      createdAt:
          (data['createdAt'] as Timestamp?)?.toDate() ?? DateTime.now(),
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

// ==================== 警报模型 ====================

enum AlertType { fall, geofenceExit, abnormalHeartRate, lowSpO2, sos, other }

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

  factory AlertRecord.fromFirestore(DocumentSnapshot doc) {
    final data = doc.data() as Map<String, dynamic>;
    return AlertRecord(
      id: doc.id,
      userId: data['userId'] ?? '',
      type: AlertType.values.firstWhere(
        (e) => e.name == data['type'],
        orElse: () => AlertType.other,
      ),
      severity: AlertSeverity.values.firstWhere(
        (e) => e.name == data['severity'],
        orElse: () => AlertSeverity.medium,
      ),
      title: data['title'] ?? '',
      message: data['message'] ?? '',
      latitude: data['latitude']?.toDouble(),
      longitude: data['longitude']?.toDouble(),
      isRead: data['isRead'] ?? false,
      isResolved: data['isResolved'] ?? false,
      createdAt:
          (data['createdAt'] as Timestamp?)?.toDate() ?? DateTime.now(),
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
