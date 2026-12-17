/// App 進入點：初始化 Firebase、匿名登入，設定主題與路由。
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
  WidgetsFlutterBinding.ensureInitialized();

  await initializeDateFormatting('zh_TW');

  await Firebase.initializeApp(
    options: DefaultFirebaseOptions.currentPlatform,
  );

  // 匿名登入，第一次使用時用配對碼綁定長者（結果顯示在設定頁）
  await AuthService().signInAndRegister();

  // 取得 FCM token 並寫入 caregivers/{uid}.fcmToken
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

      // 主題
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

      // 路由設定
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
