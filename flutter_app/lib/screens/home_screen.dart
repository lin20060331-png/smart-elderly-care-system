/// 首頁儀表板 - 長者健康資料概覽、快捷入口、即時狀態
library;

import 'dart:async';

import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../widgets/health_card.dart';

class HomeScreen extends StatefulWidget {
  const HomeScreen({super.key});

  @override
  State<HomeScreen> createState() => _HomeScreenState();
}

class _HomeScreenState extends State<HomeScreen> {
  final FirebaseService _firebaseService = FirebaseService();

  HealthData? _latestHealth;
  int _unreadAlerts = 0;

  StreamSubscription<HealthData?>? _healthSub;
  StreamSubscription<int>? _alertCountSub;
  late Stream<List<Reminder>> _remindersStream;

  @override
  void initState() {
    super.initState();
    _remindersStream = _firebaseService.streamReminders(AppConfig.ELDER_ID);
    _listenToData();
  }

  /// 監聽即時資料流（重新呼叫時會先取消舊的訂閱）
  void _listenToData() {
    _healthSub?.cancel();
    _alertCountSub?.cancel();

    // 監聽長者最新健康資料
    _healthSub = _firebaseService
        .streamLatestHealthData(AppConfig.ELDER_ID)
        .listen((data) {
      if (mounted) setState(() => _latestHealth = data);
    }, onError: (e) => debugPrint('健康資料監聽失敗: $e'));

    // 監聽未讀警報數
    _alertCountSub = _firebaseService
        .streamUnreadAlertCount(AppConfig.ELDER_ID)
        .listen((count) {
      if (mounted) setState(() => _unreadAlerts = count);
    }, onError: (e) => debugPrint('未讀警報監聽失敗: $e'));
  }

  @override
  void dispose() {
    _healthSub?.cancel();
    _alertCountSub?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final now = DateTime.now();
    final greeting = _getGreeting(now);

    return Scaffold(
      appBar: AppBar(
        title: const Text(AppConfig.APP_NAME),
        centerTitle: false,
        actions: [
          // 警報入口（含未讀數標記）
          Stack(
            children: [
              IconButton(
                onPressed: () => Navigator.pushNamed(context, '/alerts'),
                icon: const Icon(Icons.notifications_outlined),
              ),
              if (_unreadAlerts > 0)
                Positioned(
                  right: 6,
                  top: 6,
                  child: Container(
                    padding: const EdgeInsets.all(4),
                    decoration: const BoxDecoration(
                      color: Colors.red,
                      shape: BoxShape.circle,
                    ),
                    child: Text(
                      _unreadAlerts > 9 ? '9+' : '$_unreadAlerts',
                      style: const TextStyle(
                        color: Colors.white,
                        fontSize: 10,
                        fontWeight: FontWeight.bold,
                      ),
                    ),
                  ),
                ),
            ],
          ),
          IconButton(
            onPressed: () => Navigator.pushNamed(context, '/settings'),
            icon: const Icon(Icons.settings_outlined),
          ),
        ],
      ),
      body: RefreshIndicator(
        onRefresh: () async {
          // 下拉重新整理：重新建立監聽
          _listenToData();
        },
        child: SingleChildScrollView(
          physics: const AlwaysScrollableScrollPhysics(),
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              // 問候語
              Text(
                greeting,
                style: theme.textTheme.headlineSmall?.copyWith(
                  fontWeight: FontWeight.bold,
                ),
              ),
              Text(
                DateFormat('yyyy年MM月dd日 EEEE', 'zh_TW').format(now),
                style: theme.textTheme.bodyMedium?.copyWith(
                  color: Colors.grey[600],
                ),
              ),
              const SizedBox(height: 24),

              // 手動建立緊急求助紀錄
              _buildSosButton(context),
              const SizedBox(height: 24),

              // 健康資料概覽
              Text(
                '長者健康概況',
                style: theme.textTheme.titleMedium?.copyWith(
                  fontWeight: FontWeight.bold,
                ),
              ),
              const SizedBox(height: 12),
              _buildHealthGrid(),
              const SizedBox(height: 24),

              // 快捷功能入口
              Text(
                '快捷功能',
                style: theme.textTheme.titleMedium?.copyWith(
                  fontWeight: FontWeight.bold,
                ),
              ),
              const SizedBox(height: 12),
              _buildQuickActions(context),
              const SizedBox(height: 24),

              // 今日提醒
              Text(
                '今日提醒',
                style: theme.textTheme.titleMedium?.copyWith(
                  fontWeight: FontWeight.bold,
                ),
              ),
              const SizedBox(height: 12),
              _buildTodayReminders(),
            ],
          ),
        ),
      ),
    );
  }

  /// 依時段回傳問候語
  String _getGreeting(DateTime now) {
    final hour = now.hour;
    if (hour < 6) return '夜深了，請注意休息';
    if (hour < 12) return '早安';
    if (hour < 18) return '午安';
    return '晚安';
  }

  /// 緊急求助按鈕
  Widget _buildSosButton(BuildContext context) {
    return SizedBox(
      width: double.infinity,
      height: 56,
      child: ElevatedButton.icon(
        onPressed: () => _triggerSos(context),
        style: ElevatedButton.styleFrom(
          backgroundColor: Colors.red,
          foregroundColor: Colors.white,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(16),
          ),
          elevation: 4,
        ),
        icon: const Icon(Icons.sos, size: 28),
        label: const Text(
          '緊急求助',
          style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
        ),
      ),
    );
  }

  /// 確認是否建立緊急求助紀錄
  void _triggerSos(BuildContext context) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Row(
          children: [
            Icon(Icons.sos, color: Colors.red),
            SizedBox(width: 8),
            Text('緊急求助確認'),
          ],
        ),
        content: const Text('確定要建立緊急求助紀錄嗎？\n系統將記錄此事件並通知其他照護者。'),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('取消'),
          ),
          ElevatedButton(
            onPressed: () {
              Navigator.pop(ctx);
              _sendSosAlert();
            },
            style: ElevatedButton.styleFrom(backgroundColor: Colors.red),
            child: const Text('確定送出', style: TextStyle(color: Colors.white)),
          ),
        ],
      ),
    );
  }

  /// 寫入 SOS 警報
  Future<void> _sendSosAlert() async {
    final alert = AlertRecord(
      id: DateTime.now().millisecondsSinceEpoch.toString(),
      userId: AppConfig.ELDER_ID,
      type: AlertType.sos,
      severity: AlertSeverity.critical,
      title: '緊急求助',
      message: '照護者手動建立緊急求助紀錄，請立即處理！',
    );

    String result;
    Color color;
    try {
      await _firebaseService.createAlert(alert);
      result = '緊急求助紀錄已送出';
      color = Colors.red;
    } catch (e) {
      result = '送出失敗：$e';
      color = Colors.grey;
    }

    if (mounted) {
      ScaffoldMessenger.of(context).showSnackBar(
        SnackBar(content: Text(result), backgroundColor: color),
      );
    }
  }

  /// 健康資料方格
  Widget _buildHealthGrid() {
    final health = _latestHealth;
    return GridView.count(
      crossAxisCount: 2,
      shrinkWrap: true,
      physics: const NeverScrollableScrollPhysics(),
      mainAxisSpacing: 8,
      crossAxisSpacing: 8,
      childAspectRatio: 1.4,
      children: [
        HealthCard(
          title: '心率',
          value: health?.heartRate.toString() ?? '--',
          unit: 'bpm',
          icon: Icons.favorite,
          color: Colors.red,
          isAbnormal: health?.isHeartRateAbnormal ?? false,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
        HealthCard(
          title: '血氧飽和度',
          value: health?.spO2.toStringAsFixed(0) ?? '--',
          unit: '%',
          icon: Icons.air,
          color: Colors.blue,
          isAbnormal: health?.isSpO2Abnormal ?? false,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
        HealthCard(
          title: '步數',
          value: health?.steps.toString() ?? '--',
          unit: '步',
          icon: Icons.directions_walk,
          color: Colors.green,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
        HealthCard(
          title: '最後更新',
          value: health != null
              ? DateFormat('HH:mm').format(health.recordedAt)
              : '--',
          unit: health != null
              ? DateFormat('MM/dd').format(health.recordedAt)
              : '',
          icon: Icons.update,
          color: Colors.indigo,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
      ],
    );
  }

  /// 快捷功能按鈕
  Widget _buildQuickActions(BuildContext context) {
    final actions = [
      _QuickAction('即時定位', Icons.location_on, Colors.green, '/map'),
      _QuickAction('安全圍欄', Icons.fence, Colors.orange, '/geofence'),
      _QuickAction('用藥提醒', Icons.medication, Colors.purple, '/reminders'),
      _QuickAction('警報紀錄', Icons.history, Colors.red, '/alerts'),
    ];

    return GridView.builder(
      shrinkWrap: true,
      physics: const NeverScrollableScrollPhysics(),
      gridDelegate: const SliverGridDelegateWithFixedCrossAxisCount(
        crossAxisCount: 4,
        childAspectRatio: 0.85,
      ),
      itemCount: actions.length,
      itemBuilder: (context, index) {
        final action = actions[index];
        return GestureDetector(
          onTap: () => Navigator.pushNamed(context, action.route),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Container(
                padding: const EdgeInsets.all(12),
                decoration: BoxDecoration(
                  color: action.color.withOpacity(0.12),
                  borderRadius: BorderRadius.circular(16),
                ),
                child: Icon(action.icon, color: action.color, size: 28),
              ),
              const SizedBox(height: 8),
              Text(
                action.label,
                style: const TextStyle(fontSize: 12),
                textAlign: TextAlign.center,
              ),
            ],
          ),
        );
      },
    );
  }

  /// 今日提醒清單
  Widget _buildTodayReminders() {
    return StreamBuilder<List<Reminder>>(
      stream: _remindersStream,
      builder: (context, snapshot) {
        final today = DateTime.now();
        final todayReminders = (snapshot.data ?? const <Reminder>[])
            .where((r) =>
                r.scheduledTime.year == today.year &&
                r.scheduledTime.month == today.month &&
                r.scheduledTime.day == today.day)
            .toList();

        if (todayReminders.isEmpty) {
          return Card(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            child: const Padding(
              padding: EdgeInsets.all(24),
              child: Center(
                child: Text('今日沒有提醒', style: TextStyle(color: Colors.grey)),
              ),
            ),
          );
        }

        return Column(
          children: todayReminders.take(3).map((reminder) {
            return Card(
              margin: const EdgeInsets.only(bottom: 8),
              shape: RoundedRectangleBorder(
                borderRadius: BorderRadius.circular(12),
              ),
              child: ListTile(
                leading: Icon(
                  reminder.type == ReminderType.medication
                      ? Icons.medication
                      : Icons.event,
                  color: reminder.isCompleted ? Colors.grey : Colors.purple,
                ),
                title: Text(
                  reminder.title,
                  style: TextStyle(
                    decoration:
                        reminder.isCompleted ? TextDecoration.lineThrough : null,
                  ),
                ),
                subtitle: Text(
                  DateFormat('HH:mm').format(reminder.scheduledTime),
                ),
                trailing: reminder.isCompleted
                    ? const Icon(Icons.check_circle, color: Colors.green)
                    : IconButton(
                        icon: const Icon(Icons.check_circle_outline),
                        onPressed: () {
                          _firebaseService.completeReminder(reminder.id);
                        },
                      ),
              ),
            );
          }).toList(),
        );
      },
    );
  }
}

/// 快捷功能資料類別
class _QuickAction {
  final String label;
  final IconData icon;
  final Color color;
  final String route;

  _QuickAction(this.label, this.icon, this.color, this.route);
}
