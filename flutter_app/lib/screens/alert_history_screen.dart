/// 警报历史页面 - 展示所有紧急通知记录
library;

import 'package:flutter/material.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../widgets/alert_tile.dart';

class AlertHistoryScreen extends StatefulWidget {
  const AlertHistoryScreen({super.key});

  @override
  State<AlertHistoryScreen> createState() => _AlertHistoryScreenState();
}

class _AlertHistoryScreenState extends State<AlertHistoryScreen> {
  final FirebaseService _firebaseService = FirebaseService();
  static const String _demoUserId = 'demo_user_001';

  AlertType? _filterType;

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('警报历史'),
        actions: [
          // 筛选按钮
          PopupMenuButton<AlertType?>(
            icon: const Icon(Icons.filter_list),
            tooltip: '筛选类型',
            onSelected: (type) {
              setState(() => _filterType = type);
            },
            itemBuilder: (context) => [
              const PopupMenuItem(value: null, child: Text('全部')),
              const PopupMenuItem(
                  value: AlertType.fall, child: Text('跌倒检测')),
              const PopupMenuItem(
                  value: AlertType.geofenceExit, child: Text('围栏越界')),
              const PopupMenuItem(
                  value: AlertType.abnormalHeartRate, child: Text('心率异常')),
              const PopupMenuItem(
                  value: AlertType.lowSpO2, child: Text('血氧偏低')),
              const PopupMenuItem(
                  value: AlertType.sos, child: Text('紧急求助')),
            ],
          ),
        ],
      ),
      body: StreamBuilder<List<AlertRecord>>(
        stream: _firebaseService.streamAlerts(_demoUserId),
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator());
          }

          if (snapshot.hasError) {
            return Center(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  const Icon(Icons.error_outline, size: 48, color: Colors.red),
                  const SizedBox(height: 16),
                  Text('加载失败: ${snapshot.error}'),
                  const SizedBox(height: 16),
                  ElevatedButton(
                    onPressed: () => setState(() {}),
                    child: const Text('重试'),
                  ),
                ],
              ),
            );
          }

          var alerts = snapshot.data ?? [];

          // 应用筛选
          if (_filterType != null) {
            alerts = alerts.where((a) => a.type == _filterType).toList();
          }

          if (alerts.isEmpty) {
            return Center(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Icon(Icons.notifications_none,
                      size: 80, color: Colors.grey[300]),
                  const SizedBox(height: 16),
                  Text(
                    _filterType != null ? '该类型暂无警报记录' : '暂无警报记录',
                    style: TextStyle(fontSize: 16, color: Colors.grey[500]),
                  ),
                ],
              ),
            );
          }

          // 统计信息
          final unreadCount = alerts.where((a) => !a.isRead).length;
          final unresolvedCount = alerts.where((a) => !a.isResolved).length;

          return Column(
            children: [
              // 统计栏
              Container(
                padding:
                    const EdgeInsets.symmetric(horizontal: 16, vertical: 12),
                color: Theme.of(context)
                    .colorScheme
                    .surfaceContainerHighest
                    .withOpacity(0.3),
                child: Row(
                  mainAxisAlignment: MainAxisAlignment.spaceAround,
                  children: [
                    _buildStatItem('总计', alerts.length.toString(), Colors.grey),
                    _buildStatItem(
                        '未读', unreadCount.toString(), Colors.orange),
                    _buildStatItem(
                        '待处理', unresolvedCount.toString(), Colors.red),
                  ],
                ),
              ),
              // 警报列表
              Expanded(
                child: ListView.builder(
                  padding: const EdgeInsets.symmetric(vertical: 8),
                  itemCount: alerts.length,
                  itemBuilder: (context, index) {
                    final alert = alerts[index];
                    return AlertTile(
                      alert: alert,
                      onTap: () {
                        // 点击时标记已读
                        if (!alert.isRead) {
                          _firebaseService.markAlertRead(alert.id);
                        }
                        _showAlertDetail(context, alert);
                      },
                      onResolve: () {
                        _firebaseService.resolveAlert(alert.id);
                        ScaffoldMessenger.of(context).showSnackBar(
                          const SnackBar(content: Text('警报已标记为已处理')),
                        );
                      },
                    );
                  },
                ),
              ),
            ],
          );
        },
      ),
    );
  }

  /// 统计项组件
  Widget _buildStatItem(String label, String value, Color color) {
    return Column(
      children: [
        Text(
          value,
          style: TextStyle(
            fontSize: 20,
            fontWeight: FontWeight.bold,
            color: color,
          ),
        ),
        Text(label, style: TextStyle(color: Colors.grey[600], fontSize: 12)),
      ],
    );
  }

  /// 警报详情弹窗
  void _showAlertDetail(BuildContext context, AlertRecord alert) {
    showModalBottomSheet(
      context: context,
      shape: const RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(top: Radius.circular(20)),
      ),
      builder: (ctx) {
        return Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Icon(
                    _getAlertIcon(alert.type),
                    color: _getSeverityColor(alert.severity),
                    size: 28,
                  ),
                  const SizedBox(width: 12),
                  Expanded(
                    child: Text(
                      alert.title,
                      style: const TextStyle(
                        fontSize: 18,
                        fontWeight: FontWeight.bold,
                      ),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 16),
              Text(alert.message, style: const TextStyle(fontSize: 15)),
              const SizedBox(height: 12),
              if (alert.latitude != null && alert.longitude != null)
                Row(
                  children: [
                    const Icon(Icons.location_on, size: 16, color: Colors.grey),
                    const SizedBox(width: 4),
                    Text(
                      '${alert.latitude!.toStringAsFixed(6)}, ${alert.longitude!.toStringAsFixed(6)}',
                      style: const TextStyle(color: Colors.grey),
                    ),
                  ],
                ),
              const SizedBox(height: 8),
              Row(
                children: [
                  const Icon(Icons.access_time, size: 16, color: Colors.grey),
                  const SizedBox(width: 4),
                  Text(
                    alert.createdAt.toString().substring(0, 19),
                    style: const TextStyle(color: Colors.grey),
                  ),
                ],
              ),
              const SizedBox(height: 20),
              if (!alert.isResolved)
                SizedBox(
                  width: double.infinity,
                  child: ElevatedButton(
                    onPressed: () {
                      _firebaseService.resolveAlert(alert.id);
                      Navigator.pop(ctx);
                    },
                    child: const Text('标记已处理'),
                  ),
                ),
            ],
          ),
        );
      },
    );
  }

  IconData _getAlertIcon(AlertType type) {
    switch (type) {
      case AlertType.fall:
        return Icons.personal_injury;
      case AlertType.geofenceExit:
        return Icons.fence;
      case AlertType.abnormalHeartRate:
        return Icons.heart_broken;
      case AlertType.lowSpO2:
        return Icons.air;
      case AlertType.sos:
        return Icons.sos;
      case AlertType.other:
        return Icons.warning_amber;
    }
  }

  Color _getSeverityColor(AlertSeverity severity) {
    switch (severity) {
      case AlertSeverity.critical:
        return Colors.red[700]!;
      case AlertSeverity.high:
        return Colors.red;
      case AlertSeverity.medium:
        return Colors.orange;
      case AlertSeverity.low:
        return Colors.amber;
    }
  }
}
