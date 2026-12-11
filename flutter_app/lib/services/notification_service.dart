/// 通知服务 - 本地通知与推送通知处理
library;

import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:firebase_messaging/firebase_messaging.dart';
import '../config/app_config.dart';

class NotificationService {
  // 单例模式
  static final NotificationService _instance = NotificationService._internal();
  factory NotificationService() => _instance;
  NotificationService._internal();

  final FlutterLocalNotificationsPlugin _localNotifications =
      FlutterLocalNotificationsPlugin();
  final FirebaseMessaging _firebaseMessaging = FirebaseMessaging.instance;

  /// 初始化通知服务
  Future<void> initialize() async {
    // 初始化本地通知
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

    // 创建通知渠道（Android）
    await _createNotificationChannels();

    // 请求推送通知权限
    await _requestPermissions();

    // 配置 Firebase 推送消息处理
    _configureFirebaseMessaging();
  }

  /// 创建 Android 通知渠道
  Future<void> _createNotificationChannels() async {
    final androidPlugin =
        _localNotifications.resolvePlatformSpecificImplementation<
            AndroidFlutterLocalNotificationsPlugin>();

    if (androidPlugin != null) {
      // 紧急警报渠道 - 最高优先级
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_ALERT,
          '紧急警报',
          description: '跌倒检测、围栏越界等紧急通知',
          importance: Importance.max,
          playSound: true,
          enableVibration: true,
        ),
      );

      // 用药提醒渠道
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_REMINDER,
          '用药提醒',
          description: '用药和日程提醒',
          importance: Importance.high,
          playSound: true,
        ),
      );

      // 健康监测渠道
      await androidPlugin.createNotificationChannel(
        const AndroidNotificationChannel(
          AppConfig.NOTIFICATION_CHANNEL_HEALTH,
          '健康监测',
          description: '健康数据异常提醒',
          importance: Importance.high,
        ),
      );
    }
  }

  /// 请求通知权限
  Future<void> _requestPermissions() async {
    try {
      await _firebaseMessaging.requestPermission(
        alert: true,
        badge: true,
        sound: true,
        provisional: false,
      );

      // 获取 FCM token 用于推送
      final token = await _firebaseMessaging.getToken();
      if (token != null) {
        // 将 token 保存到 Firestore 用于服务端推送
        _saveFcmToken(token);
      }

      // 监听 token 刷新
      _firebaseMessaging.onTokenRefresh.listen(_saveFcmToken);
    } catch (e) {
      // 权限请求失败时静默处理，不影响应用运行
    }
  }

  /// 保存 FCM Token（可扩展为写入 Firestore）
  void _saveFcmToken(String token) {
    // 实际项目中应保存到 Firestore 的用户文档中
    // FirebaseService().updateFcmToken(userId, token);
  }

  /// 配置 Firebase 消息处理
  void _configureFirebaseMessaging() {
    // 前台收到消息时显示本地通知
    FirebaseMessaging.onMessage.listen((RemoteMessage message) {
      final notification = message.notification;
      if (notification != null) {
        showAlertNotification(
          title: notification.title ?? '新通知',
          body: notification.body ?? '',
        );
      }
    });

    // 后台点击通知时的处理
    FirebaseMessaging.onMessageOpenedApp.listen((RemoteMessage message) {
      _handleNotificationNavigation(message.data);
    });
  }

  /// 处理通知点击回调
  void _onNotificationTap(NotificationResponse response) {
    // 根据 payload 导航到对应页面
    final payload = response.payload;
    if (payload != null) {
      _handlePayloadNavigation(payload);
    }
  }

  /// 根据通知数据导航
  void _handleNotificationNavigation(Map<String, dynamic> data) {
    // 可根据 data 中的 type 字段跳转到对应页面
  }

  /// 根据 payload 导航
  void _handlePayloadNavigation(String payload) {
    // 解析 payload 跳转到对应页面
  }

  // ==================== 公开方法：发送各类通知 ====================

  /// 发送紧急警报通知（跌倒、SOS 等）
  Future<void> showAlertNotification({
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_ALERT,
      '紧急警报',
      channelDescription: '跌倒检测、围栏越界等紧急通知',
      importance: Importance.max,
      priority: Priority.max,
      playSound: true,
      enableVibration: true,
      fullScreenIntent: true, // 全屏提示，确保用户注意
    );

    const iosDetails = DarwinNotificationDetails(
      presentAlert: true,
      presentBadge: true,
      presentSound: true,
      interruptionLevel: InterruptionLevel.critical,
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

  /// 发送用药提醒通知
  Future<void> showReminderNotification({
    required int id,
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_REMINDER,
      '用药提醒',
      channelDescription: '用药和日程提醒',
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

  /// 发送健康异常通知
  Future<void> showHealthNotification({
    required String title,
    required String body,
    String? payload,
  }) async {
    const androidDetails = AndroidNotificationDetails(
      AppConfig.NOTIFICATION_CHANNEL_HEALTH,
      '健康监测',
      channelDescription: '健康数据异常提醒',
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
