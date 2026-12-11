/// 应用入口 - Firebase 初始化、主题配置、路由注册
library;

import 'package:flutter/material.dart';
import 'package:firebase_core/firebase_core.dart';

import 'config/app_config.dart';
import 'services/notification_service.dart';
import 'services/location_service.dart';
import 'screens/home_screen.dart';
import 'screens/map_screen.dart';
import 'screens/health_screen.dart';
import 'screens/reminder_screen.dart';
import 'screens/alert_history_screen.dart';
import 'screens/geofence_screen.dart';
import 'screens/settings_screen.dart';

void main() async {
  // 确保 Flutter 绑定初始化完成
  WidgetsFlutterBinding.ensureInitialized();

  // 初始化 Firebase
  await Firebase.initializeApp();

  // 初始化通知服务
  await NotificationService().initialize();

  // 初始化定位服务（使用演示用户 ID）
  await LocationService().initialize('demo_user_001');

  runApp(const ElderCareApp());
}

class ElderCareApp extends StatelessWidget {
  const ElderCareApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: AppConfig.APP_NAME,
      debugShowCheckedModeBanner: false,

      // ==================== Material Design 3 主题 ====================
      theme: ThemeData(
        useMaterial3: true,
        colorSchemeSeed: const Color(AppConfig.PRIMARY_COLOR),
        brightness: Brightness.light,
        // 大字体适配老年用户
        textTheme: const TextTheme(
          headlineSmall: TextStyle(fontSize: 24, fontWeight: FontWeight.bold),
          titleMedium: TextStyle(fontSize: 18),
          bodyLarge: TextStyle(fontSize: 16),
          bodyMedium: TextStyle(fontSize: 14),
        ),
        // 卡片圆角
        cardTheme: CardTheme(
          elevation: 2,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(16),
          ),
        ),
        // 按钮样式
        elevatedButtonTheme: ElevatedButtonThemeData(
          style: ElevatedButton.styleFrom(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            padding: const EdgeInsets.symmetric(horizontal: 24, vertical: 12),
          ),
        ),
        // AppBar 样式
        appBarTheme: const AppBarTheme(
          centerTitle: true,
          elevation: 0,
        ),
      ),

      // 深色主题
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

      // ==================== 路由配置 ====================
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

      // 未知路由处理
      onUnknownRoute: (settings) {
        return MaterialPageRoute(
          builder: (context) => Scaffold(
            appBar: AppBar(title: const Text('页面未找到')),
            body: const Center(
              child: Text('抱歉，该页面不存在', style: TextStyle(fontSize: 18)),
            ),
          ),
        );
      },
    );
  }
}
