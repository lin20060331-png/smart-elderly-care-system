/// 警报列表项组件 - 展示单条警报信息
library;

import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import '../models/user_data.dart';

class AlertTile extends StatelessWidget {
  final AlertRecord alert;
  final VoidCallback? onTap;
  final VoidCallback? onResolve;

  const AlertTile({
    super.key,
    required this.alert,
    this.onTap,
    this.onResolve,
  });

  /// 根据警报类型返回对应图标
  IconData _getAlertIcon() {
    switch (alert.type) {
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

  /// 根据严重程度返回颜色
  Color _getSeverityColor() {
    switch (alert.severity) {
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

  /// 警报类型中文名
  String _getAlertTypeName() {
    switch (alert.type) {
      case AlertType.fall:
        return '跌倒检测';
      case AlertType.geofenceExit:
        return '围栏越界';
      case AlertType.abnormalHeartRate:
        return '心率异常';
      case AlertType.lowSpO2:
        return '血氧偏低';
      case AlertType.sos:
        return '紧急求助';
      case AlertType.other:
        return '其他警报';
    }
  }

  @override
  Widget build(BuildContext context) {
    final severityColor = _getSeverityColor();
    final timeFormat = DateFormat('MM/dd HH:mm');
    final theme = Theme.of(context);

    return Card(
      margin: const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
      elevation: alert.isRead ? 0.5 : 2,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(12)),
      child: InkWell(
        onTap: onTap,
        borderRadius: BorderRadius.circular(12),
        child: Container(
          padding: const EdgeInsets.all(12),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(12),
            // 未读消息左侧显示彩色条
            border: alert.isRead
                ? null
                : Border(
                    left: BorderSide(color: severityColor, width: 4),
                  ),
          ),
          child: Row(
            children: [
              // 警报类型图标
              Container(
                padding: const EdgeInsets.all(10),
                decoration: BoxDecoration(
                  color: severityColor.withOpacity(0.12),
                  shape: BoxShape.circle,
                ),
                child: Icon(_getAlertIcon(), color: severityColor, size: 24),
              ),
              const SizedBox(width: 12),
              // 警报内容
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Row(
                      children: [
                        // 警报类型标签
                        Container(
                          padding: const EdgeInsets.symmetric(
                            horizontal: 6,
                            vertical: 2,
                          ),
                          decoration: BoxDecoration(
                            color: severityColor.withOpacity(0.1),
                            borderRadius: BorderRadius.circular(4),
                          ),
                          child: Text(
                            _getAlertTypeName(),
                            style: TextStyle(
                              fontSize: 10,
                              color: severityColor,
                              fontWeight: FontWeight.bold,
                            ),
                          ),
                        ),
                        const SizedBox(width: 8),
                        if (alert.isResolved)
                          Container(
                            padding: const EdgeInsets.symmetric(
                              horizontal: 6,
                              vertical: 2,
                            ),
                            decoration: BoxDecoration(
                              color: Colors.green.withOpacity(0.1),
                              borderRadius: BorderRadius.circular(4),
                            ),
                            child: const Text(
                              '已处理',
                              style: TextStyle(
                                fontSize: 10,
                                color: Colors.green,
                                fontWeight: FontWeight.bold,
                              ),
                            ),
                          ),
                      ],
                    ),
                    const SizedBox(height: 4),
                    // 标题
                    Text(
                      alert.title,
                      style: theme.textTheme.titleSmall?.copyWith(
                        fontWeight:
                            alert.isRead ? FontWeight.normal : FontWeight.bold,
                      ),
                    ),
                    const SizedBox(height: 2),
                    // 消息内容
                    Text(
                      alert.message,
                      style: theme.textTheme.bodySmall?.copyWith(
                        color: Colors.grey[600],
                      ),
                      maxLines: 2,
                      overflow: TextOverflow.ellipsis,
                    ),
                    const SizedBox(height: 4),
                    // 时间
                    Text(
                      timeFormat.format(alert.createdAt),
                      style: theme.textTheme.bodySmall?.copyWith(
                        color: Colors.grey[400],
                        fontSize: 11,
                      ),
                    ),
                  ],
                ),
              ),
              // 处理按钮
              if (!alert.isResolved && onResolve != null)
                IconButton(
                  onPressed: onResolve,
                  icon: const Icon(Icons.check_circle_outline),
                  color: Colors.green,
                  tooltip: '标记已处理',
                ),
            ],
          ),
        ),
      ),
    );
  }
}
