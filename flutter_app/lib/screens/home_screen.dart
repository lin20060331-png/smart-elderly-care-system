/// 主仪表盘 - 健康数据概览、快捷入口、实时状态
library;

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

  // 演示用的用户 ID，实际应从认证服务获取
  static const String _demoUserId = 'demo_user_001';

  HealthData? _latestHealth;
  int _unreadAlerts = 0;

  @override
  void initState() {
    super.initState();
    _listenToData();
  }

  /// 监听实时数据流
  void _listenToData() {
    // 监听最新健康数据
    _firebaseService.streamLatestHealthData(_demoUserId).listen((data) {
      if (mounted) {
        setState(() => _latestHealth = data);
      }
    });

    // 监听未读警报数
    _firebaseService.streamUnreadAlertCount(_demoUserId).listen((count) {
      if (mounted) {
        setState(() => _unreadAlerts = count);
      }
    });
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
          // 警报入口带未读角标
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
          // 下拉刷新，重新加载数据
          _listenToData();
        },
        child: SingleChildScrollView(
          physics: const AlwaysScrollableScrollPhysics(),
          padding: const EdgeInsets.all(16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              // 问候语
              Text(
                greeting,
                style: theme.textTheme.headlineSmall?.copyWith(
                  fontWeight: FontWeight.bold,
                ),
              ),
              Text(
                DateFormat('yyyy年MM月dd日 EEEE', 'zh_CN').format(now),
                style: theme.textTheme.bodyMedium?.copyWith(
                  color: Colors.grey[600],
                ),
              ),
              const SizedBox(height: 24),

              // 紧急求助按钮
              _buildSosButton(context),
              const SizedBox(height: 24),

              // 健康数据概览
              Text(
                '健康概览',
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

              // 最近提醒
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

  /// 根据时间段返回问候语
  String _getGreeting(DateTime now) {
    final hour = now.hour;
    if (hour < 6) return '夜深了，注意休息';
    if (hour < 12) return '早上好';
    if (hour < 18) return '下午好';
    return '晚上好';
  }

  /// 紧急 SOS 按钮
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
          '紧急求助',
          style: TextStyle(fontSize: 18, fontWeight: FontWeight.bold),
        ),
      ),
    );
  }

  /// 触发 SOS 紧急求助
  void _triggerSos(BuildContext context) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Row(
          children: [
            Icon(Icons.sos, color: Colors.red),
            SizedBox(width: 8),
            Text('紧急求助确认'),
          ],
        ),
        content: const Text('确认发送紧急求助信号？\n系统将立即通知所有紧急联系人并记录当前位置。'),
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
            child: const Text('确认发送', style: TextStyle(color: Colors.white)),
          ),
        ],
      ),
    );
  }

  /// 发送 SOS 警报
  void _sendSosAlert() {
    final alert = AlertRecord(
      id: DateTime.now().millisecondsSinceEpoch.toString(),
      userId: _demoUserId,
      type: AlertType.sos,
      severity: AlertSeverity.critical,
      title: '紧急求助',
      message: '用户主动触发紧急求助，请立即响应！',
    );
    _firebaseService.createAlert(alert);

    if (mounted) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(
          content: Text('紧急求助信号已发送'),
          backgroundColor: Colors.red,
        ),
      );
    }
  }

  /// 健康数据网格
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
          title: '血氧饱和度',
          value: health?.spO2.toStringAsFixed(1) ?? '--',
          unit: '%',
          icon: Icons.air,
          color: Colors.blue,
          isAbnormal: health?.isSpO2Abnormal ?? false,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
        HealthCard(
          title: '今日步数',
          value: health?.steps.toString() ?? '--',
          unit: '步',
          icon: Icons.directions_walk,
          color: Colors.green,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
        HealthCard(
          title: '睡眠时长',
          value: health?.sleepHours.toStringAsFixed(1) ?? '--',
          unit: '小时',
          icon: Icons.bedtime,
          color: Colors.indigo,
          onTap: () => Navigator.pushNamed(context, '/health'),
        ),
      ],
    );
  }

  /// 快捷功能按钮网格
  Widget _buildQuickActions(BuildContext context) {
    final actions = [
      _QuickAction('实时定位', Icons.location_on, Colors.green, '/map'),
      _QuickAction('安全围栏', Icons.fence, Colors.orange, '/geofence'),
      _QuickAction('用药提醒', Icons.medication, Colors.purple, '/reminders'),
      _QuickAction('警报历史', Icons.history, Colors.red, '/alerts'),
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

  /// 今日提醒列表
  Widget _buildTodayReminders() {
    return StreamBuilder<List<Reminder>>(
      stream: _firebaseService.streamReminders(_demoUserId),
      builder: (context, snapshot) {
        if (!snapshot.hasData || snapshot.data!.isEmpty) {
          return Card(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            child: const Padding(
              padding: EdgeInsets.all(24),
              child: Center(
                child: Text(
                  '今日暂无提醒',
                  style: TextStyle(color: Colors.grey),
                ),
              ),
            ),
          );
        }

        // 筛选今日提醒
        final today = DateTime.now();
        final todayReminders = snapshot.data!.where((r) {
          return r.scheduledTime.year == today.year &&
              r.scheduledTime.month == today.month &&
              r.scheduledTime.day == today.day;
        }).toList();

        if (todayReminders.isEmpty) {
          return Card(
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(12),
            ),
            child: const Padding(
              padding: EdgeInsets.all(24),
              child: Center(
                child: Text('今日暂无提醒', style: TextStyle(color: Colors.grey)),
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

/// 快捷功能数据类
class _QuickAction {
  final String label;
  final IconData icon;
  final Color color;
  final String route;

  _QuickAction(this.label, this.icon, this.color, this.route);
}
