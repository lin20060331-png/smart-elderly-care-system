/// 警報紀錄頁面 - 顯示所有緊急通知紀錄
library;

import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../config/app_config.dart';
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

  AlertType? _filterType;

  // 只建立一次資料流，避免切換篩選時重新訂閱造成畫面閃爍
  late Stream<List<AlertRecord>> _alertsStream =
      _firebaseService.streamAlerts(AppConfig.ELDER_ID);

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('警報紀錄'),
        actions: [
          // 篩選按鈕
          // 以字串作為選項值：值為 null 的選項會被視為「取消」而不觸發 onSelected
          PopupMenuButton<String>(
            icon: const Icon(Icons.filter_list),
            tooltip: '篩選類型',
            onSelected: (value) {
              setState(() {
                _filterType = value == 'all'
                    ? null
                    : AlertType.values.firstWhere(
                        (t) => t.name == value,
                        orElse: () => AlertType.other,
                      );
              });
            },
            itemBuilder: (context) => [
              const PopupMenuItem(value: 'all', child: Text('全部')),
              PopupMenuItem(
                  value: AlertType.fall.name, child: const Text('跌倒偵測')),
              PopupMenuItem(
                  value: AlertType.geofenceExit.name,
                  child: const Text('離開安全圍欄')),
              PopupMenuItem(
                  value: AlertType.abnormalHeartRate.name,
                  child: const Text('心率異常')),
              PopupMenuItem(
                  value: AlertType.lowSpO2.name, child: const Text('血氧偏低')),
              PopupMenuItem(
                  value: AlertType.sos.name, child: const Text('緊急求助')),
              PopupMenuItem(
                  value: AlertType.other.name, child: const Text('其他')),
            ],
          ),
        ],
      ),
      body: StreamBuilder<List<AlertRecord>>(
        stream: _alertsStream,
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
                  Text('載入失敗：${snapshot.error}'),
                  const SizedBox(height: 16),
                  ElevatedButton(
                    onPressed: () => setState(() {
                      _alertsStream =
                          _firebaseService.streamAlerts(AppConfig.ELDER_ID);
                    }),
                    child: const Text('重試'),
                  ),
                ],
              ),
            );
          }

          var alerts = snapshot.data ?? [];

          // 套用篩選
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
                    _filterType != null ? '此類型沒有警報紀錄' : '目前沒有警報紀錄',
                    style: TextStyle(fontSize: 16, color: Colors.grey[500]),
                  ),
                ],
              ),
            );
          }

          // 統計資訊
          final unreadCount = alerts.where((a) => !a.isRead).length;
          final unresolvedCount = alerts.where((a) => !a.isResolved).length;

          return Column(
            children: [
              // 統計欄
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
                    _buildStatItem('總計', alerts.length.toString(), Colors.grey),
                    _buildStatItem(
                        '未讀', unreadCount.toString(), Colors.orange),
                    _buildStatItem(
                        '待處理', unresolvedCount.toString(), Colors.red),
                  ],
                ),
              ),
              // 警報列表
              Expanded(
                child: ListView.builder(
                  padding: const EdgeInsets.symmetric(vertical: 8),
                  itemCount: alerts.length,
                  itemBuilder: (context, index) {
                    final alert = alerts[index];
                    return AlertTile(
                      alert: alert,
                      onTap: () {
                        // 點選時標記為已讀
                        if (!alert.isRead) {
                          _firebaseService.markAlertRead(alert.id);
                        }
                        _showAlertDetail(context, alert);
                      },
                      onResolve: () {
                        _firebaseService.resolveAlert(alert.id);
                        ScaffoldMessenger.of(context).showSnackBar(
                          const SnackBar(content: Text('警報已標記為已處理')),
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

  /// 統計項目元件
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

  /// 警報詳細資訊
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
                    DateFormat('yyyy/MM/dd HH:mm:ss').format(alert.createdAt),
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
                    child: const Text('標記已處理'),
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
