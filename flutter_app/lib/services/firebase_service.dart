/// Firebase 服务层 - 封装所有 Firestore CRUD 操作与实时监听
library;

import 'package:cloud_firestore/cloud_firestore.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';

class FirebaseService {
  final FirebaseFirestore _db = FirebaseFirestore.instance;

  // ==================== 单例模式 ====================
  static final FirebaseService _instance = FirebaseService._internal();
  factory FirebaseService() => _instance;
  FirebaseService._internal();

  // ==================== 用户操作 ====================

  /// 创建或更新用户信息
  Future<void> saveUser(UserData user) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_USERS)
          .doc(user.uid)
          .set(user.toFirestore(), SetOptions(merge: true));
    } catch (e) {
      throw Exception('保存用户数据失败: $e');
    }
  }

  /// 获取用户信息
  Future<UserData?> getUser(String uid) async {
    try {
      final doc =
          await _db.collection(AppConfig.COLLECTION_USERS).doc(uid).get();
      if (doc.exists) {
        return UserData.fromFirestore(doc);
      }
      return null;
    } catch (e) {
      throw Exception('获取用户数据失败: $e');
    }
  }

  // ==================== 健康数据操作 ====================

  /// 保存健康数据记录
  Future<void> saveHealthData(HealthData data) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_HEALTH)
          .doc(data.id)
          .set(data.toFirestore());
    } catch (e) {
      throw Exception('保存健康数据失败: $e');
    }
  }

  /// 实时监听最新健康数据
  Stream<HealthData?> streamLatestHealthData(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_HEALTH)
        .where('userId', isEqualTo: userId)
        .orderBy('recordedAt', descending: true)
        .limit(1)
        .snapshots()
        .map((snapshot) {
          if (snapshot.docs.isEmpty) return null;
          return HealthData.fromFirestore(snapshot.docs.first);
        });
  }

  /// 获取指定日期范围的健康数据（用于图表展示）
  Future<List<HealthData>> getHealthHistory(
    String userId, {
    required DateTime startDate,
    required DateTime endDate,
  }) async {
    try {
      final snapshot = await _db
          .collection(AppConfig.COLLECTION_HEALTH)
          .where('userId', isEqualTo: userId)
          .where('recordedAt',
              isGreaterThanOrEqualTo: Timestamp.fromDate(startDate))
          .where('recordedAt',
              isLessThanOrEqualTo: Timestamp.fromDate(endDate))
          .orderBy('recordedAt', descending: false)
          .get();
      return snapshot.docs.map((d) => HealthData.fromFirestore(d)).toList();
    } catch (e) {
      throw Exception('获取健康历史失败: $e');
    }
  }

  // ==================== 位置数据操作 ====================

  /// 保存位置记录
  Future<void> saveLocation(LocationData location) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_LOCATIONS)
          .doc(location.id)
          .set(location.toFirestore());
    } catch (e) {
      throw Exception('保存位置数据失败: $e');
    }
  }

  /// 实时监听最新位置
  Stream<LocationData?> streamLatestLocation(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_LOCATIONS)
        .where('userId', isEqualTo: userId)
        .orderBy('timestamp', descending: true)
        .limit(1)
        .snapshots()
        .map((snapshot) {
          if (snapshot.docs.isEmpty) return null;
          return LocationData.fromFirestore(snapshot.docs.first);
        });
  }

  /// 获取位置轨迹历史
  Future<List<LocationData>> getLocationHistory(
    String userId, {
    required DateTime startDate,
    required DateTime endDate,
  }) async {
    try {
      final snapshot = await _db
          .collection(AppConfig.COLLECTION_LOCATIONS)
          .where('userId', isEqualTo: userId)
          .where('timestamp',
              isGreaterThanOrEqualTo: Timestamp.fromDate(startDate))
          .where('timestamp',
              isLessThanOrEqualTo: Timestamp.fromDate(endDate))
          .orderBy('timestamp', descending: false)
          .get();
      return snapshot.docs.map((d) => LocationData.fromFirestore(d)).toList();
    } catch (e) {
      throw Exception('获取位置历史失败: $e');
    }
  }

  // ==================== 地理围栏操作 ====================

  /// 保存地理围栏
  Future<void> saveGeofence(GeofenceData geofence) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofence.id)
          .set(geofence.toFirestore());
    } catch (e) {
      throw Exception('保存地理围栏失败: $e');
    }
  }

  /// 获取所有围栏
  Stream<List<GeofenceData>> streamGeofences(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_GEOFENCES)
        .where('userId', isEqualTo: userId)
        .snapshots()
        .map((snapshot) =>
            snapshot.docs.map((d) => GeofenceData.fromFirestore(d)).toList());
  }

  /// 删除地理围栏
  Future<void> deleteGeofence(String geofenceId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofenceId)
          .delete();
    } catch (e) {
      throw Exception('删除地理围栏失败: $e');
    }
  }

  /// 更新围栏激活状态
  Future<void> toggleGeofence(String geofenceId, bool isActive) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofenceId)
          .update({'isActive': isActive});
    } catch (e) {
      throw Exception('更新围栏状态失败: $e');
    }
  }

  // ==================== 提醒操作 ====================

  /// 保存提醒
  Future<void> saveReminder(Reminder reminder) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminder.id)
          .set(reminder.toFirestore());
    } catch (e) {
      throw Exception('保存提醒失败: $e');
    }
  }

  /// 实时监听提醒列表
  Stream<List<Reminder>> streamReminders(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_REMINDERS)
        .where('userId', isEqualTo: userId)
        .orderBy('scheduledTime', descending: false)
        .snapshots()
        .map((snapshot) =>
            snapshot.docs.map((d) => Reminder.fromFirestore(d)).toList());
  }

  /// 标记提醒完成
  Future<void> completeReminder(String reminderId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminderId)
          .update({'isCompleted': true});
    } catch (e) {
      throw Exception('更新提醒状态失败: $e');
    }
  }

  /// 删除提醒
  Future<void> deleteReminder(String reminderId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminderId)
          .delete();
    } catch (e) {
      throw Exception('删除提醒失败: $e');
    }
  }

  // ==================== 警报操作 ====================

  /// 创建警报记录
  Future<void> createAlert(AlertRecord alert) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alert.id)
          .set(alert.toFirestore());
    } catch (e) {
      throw Exception('创建警报失败: $e');
    }
  }

  /// 实时监听警报列表
  Stream<List<AlertRecord>> streamAlerts(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_ALERTS)
        .where('userId', isEqualTo: userId)
        .orderBy('createdAt', descending: true)
        .limit(50)
        .snapshots()
        .map((snapshot) =>
            snapshot.docs.map((d) => AlertRecord.fromFirestore(d)).toList());
  }

  /// 标记警报已读
  Future<void> markAlertRead(String alertId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alertId)
          .update({'isRead': true});
    } catch (e) {
      throw Exception('标记警报已读失败: $e');
    }
  }

  /// 标记警报已解决
  Future<void> resolveAlert(String alertId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alertId)
          .update({'isResolved': true, 'isRead': true});
    } catch (e) {
      throw Exception('解决警报失败: $e');
    }
  }

  /// 获取未读警报数
  Stream<int> streamUnreadAlertCount(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_ALERTS)
        .where('userId', isEqualTo: userId)
        .where('isRead', isEqualTo: false)
        .snapshots()
        .map((snapshot) => snapshot.docs.length);
  }
}
