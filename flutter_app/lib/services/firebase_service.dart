/// Firestore 讀寫與即時監聽
library;

import 'dart:async';

import 'package:cloud_firestore/cloud_firestore.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';

class FirebaseService {
  final FirebaseFirestore _db = FirebaseFirestore.instance;

  static final FirebaseService _instance = FirebaseService._internal();
  factory FirebaseService() => _instance;
  FirebaseService._internal();

  // 照護者（caregivers/{authUid}）

  /// 建立或更新照護者文件 caregivers/{uid} 的 fcmToken、updatedAt。
  /// elderIds 只能由 Cloud Functions 在配對碼驗證通過後寫入。
  Future<void> upsertCaregiver(String uid, {String? fcmToken}) async {
    final data = <String, dynamic>{
      'updatedAt': FieldValue.serverTimestamp(),
    };
    if (fcmToken != null) {
      data['fcmToken'] = fcmToken;
    }
    await _db
        .collection(AppConfig.COLLECTION_CAREGIVERS)
        .doc(uid)
        .set(data, SetOptions(merge: true));
  }

  /// 照護者是否已綁定這位長者
  Future<bool> isBoundTo(String uid, String elderId) async {
    final doc =
        await _db.collection(AppConfig.COLLECTION_CAREGIVERS).doc(uid).get();
    final ids = doc.data()?['elderIds'];
    return ids is List && ids.contains(elderId);
  }

  /// 用配對碼申請綁定長者：建立 bindRequests/{uid}，等 Cloud Functions 處理。
  /// 成功回傳 null，失敗回傳原因。
  Future<String?> requestBinding(
    String uid,
    String elderId,
    String pairingCode, {
    Duration timeout = const Duration(seconds: 20),
  }) async {
    final reqRef = _db.collection(AppConfig.COLLECTION_BIND_REQUESTS).doc(uid);
    final cgRef = _db.collection(AppConfig.COLLECTION_CAREGIVERS).doc(uid);

    // 上一次被拒絕的申請要先刪掉，Cloud Functions 只在建立時處理
    await reqRef.delete();
    await reqRef.set({
      'elderId': elderId,
      'pairingCode': pairingCode,
      'createdAt': FieldValue.serverTimestamp(),
    });

    final completer = Completer<String?>();
    final cgSub = cgRef.snapshots().listen((snap) {
      final ids = snap.data()?['elderIds'];
      if (ids is List && ids.contains(elderId) && !completer.isCompleted) {
        completer.complete(null);
      }
    }, onError: (_) {});
    final reqSub = reqRef.snapshots().listen((snap) {
      final data = snap.data();
      if (data != null &&
          data['status'] == 'rejected' &&
          !completer.isCompleted) {
        completer.complete((data['reason'] as String?) ?? '綁定失敗');
      }
    }, onError: (_) {});

    try {
      return await completer.future.timeout(
        timeout,
        onTimeout: () => '綁定逾時，請確認網路連線與 Cloud Functions 已部署',
      );
    } finally {
      await cgSub.cancel();
      await reqSub.cancel();
    }
  }

  // 長者基本資料（users/{elderId}）
  // 文件 ID 即長者 ID；安全規則僅允許負責此長者的照護者讀寫。

  /// 建立或更新長者基本資料（user.uid 為長者 ID）
  Future<void> saveUser(UserData user) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_USERS)
          .doc(user.uid)
          .set(user.toFirestore(), SetOptions(merge: true));
    } catch (e) {
      throw Exception('儲存使用者資料失敗: $e');
    }
  }

  /// 取得長者基本資料；文件不存在時回傳 null
  Future<UserData?> getUser(String elderId) async {
    try {
      final doc =
          await _db.collection(AppConfig.COLLECTION_USERS).doc(elderId).get();
      if (doc.exists) {
        return UserData.fromFirestore(doc);
      }
      return null;
    } catch (e) {
      throw Exception('取得使用者資料失敗: $e');
    }
  }

  // 健康資料（唯讀）
  // health_records 僅由 Cloud Functions 寫入，App 只能讀取（見 firestore.rules）。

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

  /// 取得指定日期範圍的健康資料（用於圖表）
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
      throw Exception('取得健康歷史資料失敗: $e');
    }
  }

  // 位置（唯讀）
  // locations 僅由 Cloud Functions 寫入，App 只能讀取。

  /// 即時監聽長者最新位置（由 ESP32 GPS → Cloud Functions 寫入 locations）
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
      throw Exception('取得位置歷史資料失敗: $e');
    }
  }

  // 地理圍欄
  // 圍欄由 App 寫入；越界判斷由 Cloud Functions 依 ESP32 GPS 位置執行。

  Future<void> saveGeofence(GeofenceData geofence) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofence.id)
          .set(geofence.toFirestore());
    } catch (e) {
      throw Exception('儲存地理圍欄失敗: $e');
    }
  }

  Stream<List<GeofenceData>> streamGeofences(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_GEOFENCES)
        .where('userId', isEqualTo: userId)
        .snapshots()
        .map((snapshot) =>
            snapshot.docs.map((d) => GeofenceData.fromFirestore(d)).toList());
  }

  Future<void> deleteGeofence(String geofenceId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofenceId)
          .delete();
    } catch (e) {
      throw Exception('刪除地理圍欄失敗: $e');
    }
  }

  Future<void> toggleGeofence(String geofenceId, bool isActive) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_GEOFENCES)
          .doc(geofenceId)
          .update({'isActive': isActive});
    } catch (e) {
      throw Exception('更新圍欄狀態失敗: $e');
    }
  }

  // 提醒

  Future<void> saveReminder(Reminder reminder) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminder.id)
          .set(reminder.toFirestore());
    } catch (e) {
      throw Exception('儲存提醒失敗: $e');
    }
  }

  Stream<List<Reminder>> streamReminders(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_REMINDERS)
        .where('userId', isEqualTo: userId)
        .orderBy('scheduledTime', descending: false)
        .snapshots()
        .map((snapshot) =>
            snapshot.docs.map((d) => Reminder.fromFirestore(d)).toList());
  }

  Future<void> completeReminder(String reminderId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminderId)
          .update({'isCompleted': true});
    } catch (e) {
      throw Exception('更新提醒狀態失敗: $e');
    }
  }

  Future<void> deleteReminder(String reminderId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_REMINDERS)
          .doc(reminderId)
          .delete();
    } catch (e) {
      throw Exception('刪除提醒失敗: $e');
    }
  }

  // 警報

  /// 建立警報紀錄（例如照護者手動建立的緊急求助紀錄）
  Future<void> createAlert(AlertRecord alert) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alert.id)
          .set(alert.toFirestore());
    } catch (e) {
      throw Exception('建立警報失敗: $e');
    }
  }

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

  Future<void> markAlertRead(String alertId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alertId)
          .update({'isRead': true});
    } catch (e) {
      throw Exception('標記警報已讀失敗: $e');
    }
  }

  Future<void> resolveAlert(String alertId) async {
    try {
      await _db
          .collection(AppConfig.COLLECTION_ALERTS)
          .doc(alertId)
          .update({'isResolved': true, 'isRead': true});
    } catch (e) {
      throw Exception('標記警報已處理失敗: $e');
    }
  }

  Stream<int> streamUnreadAlertCount(String userId) {
    return _db
        .collection(AppConfig.COLLECTION_ALERTS)
        .where('userId', isEqualTo: userId)
        .where('isRead', isEqualTo: false)
        .snapshots()
        .map((snapshot) => snapshot.docs.length);
  }
}
