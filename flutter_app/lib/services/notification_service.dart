/// 通知服務 - 本機通知與 FCM 推播處理
library;

import 'package:flutter/material.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:firebase_messaging/firebase_messaging.dart';
import '../config/app_config.dart';
import 'auth_service.dart';
import 'firebase_service.dart';

class NotificationService {
  // 單例模式
  static final NotificationService _instance = NotificationService._internal();
  factory NotificationService() => _instance;
  NotificationService._internal();

  /// 全域導覽鍵，讓點選通知時可切換到對應頁面（由 MaterialApp 使用）
  static final GlobalKey<NavigatorState> navigatorKey =
      GlobalKey<NavigatorState>();

  final FlutterLocalNotificationsPlugin _localNotifications =
      FlutterLocalNotificationsPlugin();
  final FirebaseMessaging _firebaseMessaging = FirebaseMessaging.instance;

  /// 初始化通知服務（須在 Firebase 初始化與匿名登入之後呼叫）
  Future<void> initialize() async {
    // 初始化本機通知
    const androidSettings =
        AndroidInitializationSettings('@mipmap/ic_launcher');
    const iosSettings = DarwinInitializationSettings(
      requestAlertPermission: true,
      requestBadgePermission: true,
      requestSoundPermission: true,
    );
    const initSettings = InitializationSettings(
      android: androidSettings,
      iOS: iosSettings,
    );

    await _localNotifications.initialize(
      initSettings,
      onDidReceiveNotificationResponse: _onNotificationTap,
    );

    // 建立通知頻道（Android）
    await _createNotificationChannels();

    // 請求推播權限並註冊 FCM token
    await _requestPermissionsAndRegisterToken();

    // 設定 FCM 訊息處理
    await _configureFirebaseMessaging();
  }

  /// 建立 Android 通知頻道
  Future<void> _createNotificationChannels() async {
    final androidPlugin =
        _localNotifications.resolvePlatformSpecificImplementation<
            AndroidFlutterLocalNotificationsPlugin>();

    if (androidPlugin != null) {
      // 緊急警報頻道 - 最高優先等級
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_ALERT,
          '緊急警報',
          description: '跌倒偵測、離開安全圍欄等緊急通知',
          importance: Importance.max,
          playSound: true,
          enableVibration: true,
        ),
      );

      // 用藥提醒頻道
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_REMINDER,
          '用藥提醒',
          description: '用藥與行程提醒',
          importance: Importance.high,
          playSound: true,
        ),
      );

      // 健康監測頻道
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_HEALTH,
          '健康監測',
          description: '健康資料異常提醒',
          importance: Importance.high,
        ),
      );
    }
  }

  /// 請求通知權限，取得 FCM token 並寫入 caregivers/{uid}
  Future<void> _requestPermissionsAndRegisterToken() async {
    try {
      await _firebaseMessaging.requestPermission(
        alert: true,
        badge: true,
        sound: true,
        provisional: false,
      );

      final token = await _firebaseMessaging.getToken();
      if (token != null) {
        await _saveFcmToken(token);
      }

      // token 更新時同步寫回 Firestore
      _firebaseMessaging.onTokenRefresh.listen(_saveFcmToken);
    } catch (e) {
      // 權限請求或取得 token 失敗時不影響 App 執行
      debugPrint('FCM 權限或 token 取得失敗: $e');
    }
  }

  /// 將 FCM token 寫入 caregivers/{uid}.fcmToken，供 Cloud Functions 推播使用
  Future<void> _saveFcmToken(String token) async {
    final uid = AuthService().uid;
    if (uid == null) {
      debugPrint('尚未登入，無法儲存 FCM token');
      return;
    }
    try {
      await FirebaseService().upsertCaregiver(uid, fcmToken: token);
    } catch (e) {
      debugPrint('儲存 FCM token 失敗: $e');
    }
  }

  /// 設定 FCM 訊息處理
  Future<void> _configureFirebaseMessaging() async {
    // App 在前景收到訊息時，以本機通知顯示
    FirebaseMessaging.onMessage.listen((RemoteMessage message) {
      final notification = message.notification;
      if (notification != null) {
        showAlertNotification(
          title: notification.title ?? '新通知',
          body: notification.body ?? '',
          payload: 'alert',
        );
      }
    });

    // App 在背景時點選推播
    FirebaseMessaging.onMessageOpenedApp.listen((RemoteMessage message) {
      _openAlerts();
    });

    // App 由推播啟動（原本已關閉）
    try {
      final initial = await _firebaseMessaging.getInitialMessage();
      if (initial != null) {
        WidgetsBinding.instance.addPostFrameCallback((_) => _openAlerts());
      }
    } catch (e) {
      debugPrint('讀取啟動推播失敗: $e');
    }
  }

  /// 點選本機通知的回呼
  void _onNotificationTap(NotificationResponse response) {
    switch (response.payload) {
      case 'reminder':
        navigatorKey.currentState?.pushNamed('/reminders');
        break;
      case 'health':
        navigatorKey.currentState?.pushNamed('/health');
        break;
      default:
        _openAlerts();
    }
  }

  void _openAlerts() {
    navigatorKey.currentState?.pushNamed('/alerts');
  }

  // ==================== 公開方法：發送各類通知 ====================

  /// 發送緊急警報通知（跌倒、SOS 等）
  Future<void> showAlertNotification({
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_ALERT,
      '緊急警報',
      channelDescription: '跌倒偵測、離開安全圍欄等緊急通知',
      importance: Importance.max,
      priority: Priority.max,
      playSound: true,
      enableVibration: true,
    );

    const iosDetails = DarwinNotificationDetails(
      presentAlert: true,
      presentBadge: true,
      presentSound: true,
      interruptionLevel: InterruptionLevel.timeSensitive,
    );

    const details = NotificationDetails(
      android: androidDetails,
      iOS: iosDetails,
    );

    await _localNotifications.show(
      DateTime.now().millisecondsSinceEpoch.remainder(100000),
      title,
      body,
      details,
      payload: payload ?? 'alert',
    );
  }

  /// 發送用藥提醒通知
  Future<void> showReminderNotification({
    required int id,
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_REMINDER,
      '用藥提醒',
      channelDescription: '用藥與行程提醒',
      importance: Importance.high,
      priority: Priority.high,
      playSound: true,
    );

    const iosDetails = DarwinNotificationDetails(
      presentAlert: true,
      presentBadge: true,
      presentSound: true,
    );

    const details = NotificationDetails(
      android: androidDetails,
      iOS: iosDetails,
    );

    await _localNotifications.show(id, title, body, details,
        payload: payload ?? 'reminder');
  }

  /// 發送健康異常通知
  Future<void> showHealthNotification({
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_HEALTH,
      '健康監測',
      channelDescription: '健康資料異常提醒',
      importance: Importance.high,
      priority: Priority.high,
    );

    const iosDetails = DarwinNotificationDetails(
      presentAlert: true,
      presentBadge: true,
      presentSound: true,
    );

    const details = NotificationDetails(
      android: androidDetails,
      iOS: iosDetails,
    );

    await _localNotifications.show(
      DateTime.now().millisecondsSinceEpoch.remainder(100000),
      title,
      body,
      details,
      payload: payload ?? 'health',
    );
  }

  /// 取消指定通知
  Future<void> cancelNotification(int id) async {
    await _localNotifications.cancel(id);
  }

  /// 取消所有通知
  Future<void> cancelAllNotifications() async {
    await _localNotifications.cancelAll();
  }
}
