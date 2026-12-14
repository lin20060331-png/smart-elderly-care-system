/// 警報列表項目元件 - 顯示單則警報資訊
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

  /// 依警報類型回傳對應圖示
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

  /// 依嚴重程度回傳顏色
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

  /// 警報類型中文名稱
  String _getAlertTypeName() {
    switch (alert.type) {
      case AlertType.fall:
        return '跌倒偵測';
      case AlertType.geofenceExit:
        return '圍欄越界';
      case AlertType.abnormalHeartRate:
        return '心率異常';
      case AlertType.lowSpO2:
        return '血氧偏低';
      case AlertType.sos:
        return '緊急求助';
      case AlertType.other:
        return '其他警報';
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
            // 未讀訊息左側顯示彩色條
            border: alert.isRead
                ? null
                : Border(
                    left: BorderSide(color: severityColor, width: 4),
                  ),
          ),
          child: Row(
            children: [
              // 警報類型圖示
              Container(
                padding: const EdgeInsets.all(10),
                decoration: BoxDecoration(
                  color: severityColor.withOpacity(0.12),
                  shape: BoxShape.circle,
                ),
                child: Icon(_getAlertIcon(), color: severityColor, size: 24),
              ),
              const SizedBox(width: 12),
              // 警報內容
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Row(
                      children: [
                        // 警報類型標籤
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
                              '已處理',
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
                    // 標題
                    Text(
                      alert.title,
                      style: theme.textTheme.titleSmall?.copyWith(
                        fontWeight:
                            alert.isRead ? FontWeight.normal : FontWeight.bold,
                      ),
                    ),
                    const SizedBox(height: 2),
                    // 訊息內容
                    Text(
                      alert.message,
                      style: theme.textTheme.bodySmall?.copyWith(
                        color: Colors.grey[600],
                      ),
                      maxLines: 2,
                      overflow: TextOverflow.ellipsis,
                    ),
                    const SizedBox(height: 4),
                    // 時間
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
              // 處理按鈕
              if (!alert.isResolved && onResolve != null)
                IconButton(
                  onPressed: onResolve,
                  icon: const Icon(Icons.check_circle_outline),
                  color: Colors.green,
                  tooltip: '標記已處理',
                ),
            ],
          ),
        ),
      ),
    );
  }
}
