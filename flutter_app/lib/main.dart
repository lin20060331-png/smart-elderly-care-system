/// App 進入點 - Firebase 初始化、匿名登入、主題設定、路由註冊
library;

import 'package:flutter/material.dart';
import 'package:firebase_core/firebase_core.dart';
import 'package:intl/date_symbol_data_local.dart';

// 由 `flutterfire configure` 產生，請勿手動編寫（見 SETUP.md）
import 'firebase_options.dart';

import 'config/app_config.dart';
import 'services/auth_service.dart';
import 'services/notification_service.dart';
import 'screens/home_screen.dart';
import 'screens/map_screen.dart';
import 'screens/health_screen.dart';
import 'screens/reminder_screen.dart';
import 'screens/alert_history_screen.dart';
import 'screens/geofence_screen.dart';
import 'screens/settings_screen.dart';

Future<void> main() async {
  // 確保 Flutter 綁定初始化完成
  WidgetsFlutterBinding.ensureInitialized();

  // 載入繁體中文日期格式
  await initializeDateFormatting('zh_TW');

  // 初始化 Firebase
  await Firebase.initializeApp(
    options: DefaultFirebaseOptions.currentPlatform,
  );

  // 匿名登入，並寫入 caregivers/{uid} = { elderIds: [ELDER_ID], ... }
  await AuthService().signInAndRegister();

  // 初始化通知服務（取得 FCM token 並寫入 caregivers/{uid}.fcmToken）
  try {
    await NotificationService().initialize();
  } catch (e) {
    debugPrint('通知服務初始化失敗: $e');
  }

  runApp(const ElderCareApp());
}

class ElderCareApp extends StatelessWidget {
  const ElderCareApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: AppConfig.APP_NAME,
      debugShowCheckedModeBanner: false,
      navigatorKey: NotificationService.navigatorKey,

      // ==================== Material Design 3 主題 ====================
      theme: ThemeData(
        useMaterial3: true,
        colorSchemeSeed: const Color(AppConfig.PRIMARY_COLOR),
        brightness: Brightness.light,
        // 放大字體，方便長者與照護者閱讀
        textTheme: const TextTheme(
          headlineSmall: TextStyle(fontSize: 24, fontWeight: FontWeight.bold),
          titleMedium: TextStyle(fontSize: 18),
          bodyLarge: TextStyle(fontSize: 16),
          bodyMedium: TextStyle(fontSize: 14),
        ),
        // 按鈕樣式
        elevatedButtonTheme: ElevatedButtonThemeData(
          style: ElevatedButton.styleFrom(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            padding: const EdgeInsets.symmetric(horizontal: 24, vertical: 12),
          ),
        ),
        // AppBar 樣式
        appBarTheme: const AppBarTheme(
          centerTitle: true,
          elevation: 0,
        ),
      ),

      // 深色主題
      darkTheme: ThemeData(
        useMaterial3: true,
        colorSchemeSeed: const Color(AppConfig.PRIMARY_COLOR),
        brightness: Brightness.dark,
        textTheme: const TextTheme(
          headlineSmall: TextStyle(fontSize: 24, fontWeight: FontWeight.bold),
          titleMedium: TextStyle(fontSize: 18),
          bodyLarge: TextStyle(fontSize: 16),
          bodyMedium: TextStyle(fontSize: 14),
        ),
      ),

      themeMode: ThemeMode.system,

      // ==================== 路由設定 ====================
      initialRoute: '/',
      routes: {
        '/': (context) => const HomeScreen(),
        '/map': (context) => const MapScreen(),
        '/health': (context) => const HealthScreen(),
        '/reminders': (context) => const ReminderScreen(),
        '/alerts': (context) => const AlertHistoryScreen(),
        '/geofence': (context) => const GeofenceScreen(),
        '/settings': (context) => const SettingsScreen(),
      },

      // 未知路由處理
      onUnknownRoute: (settings) {
        return MaterialPageRoute(
          builder: (context) => Scaffold(
            appBar: AppBar(title: const Text('找不到頁面')),
            body: const Center(
              child: Text('抱歉，此頁面不存在', style: TextStyle(fontSize: 18)),
            ),
          ),
        );
      },
    );
  }
}
