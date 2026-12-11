/// 用药与日程提醒管理页面
library;

import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'package:uuid/uuid.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../services/notification_service.dart';

class ReminderScreen extends StatefulWidget {
  const ReminderScreen({super.key});

  @override
  State<ReminderScreen> createState() => _ReminderScreenState();
}

class _ReminderScreenState extends State<ReminderScreen> {
  final FirebaseService _firebaseService = FirebaseService();
  final NotificationService _notificationService = NotificationService();
  static const String _demoUserId = 'demo_user_001';

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('用药与日程提醒'),
        actions: [
          IconButton(
            onPressed: () => _showAddReminderDialog(context),
            icon: const Icon(Icons.add),
            tooltip: '新增提醒',
          ),
        ],
      ),
      body: StreamBuilder<List<Reminder>>(
        stream: _firebaseService.streamReminders(_demoUserId),
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator());
          }

          if (snapshot.hasError) {
            return Center(child: Text('加载失败: ${snapshot.error}'));
          }

          final reminders = snapshot.data ?? [];

          if (reminders.isEmpty) {
            return _buildEmptyState();
          }

          // 按日期分组：今日、明日、以后
          final now = DateTime.now();
          final todayReminders = <Reminder>[];
          final upcomingReminders = <Reminder>[];
          final completedReminders = <Reminder>[];

          for (final r in reminders) {
            if (r.isCompleted) {
              completedReminders.add(r);
            } else if (r.scheduledTime.day == now.day &&
                r.scheduledTime.month == now.month &&
                r.scheduledTime.year == now.year) {
              todayReminders.add(r);
            } else {
              upcomingReminders.add(r);
            }
          }

          return ListView(
            padding: const EdgeInsets.all(16),
            children: [
              // 今日提醒
              if (todayReminders.isNotEmpty) ...[
                _buildSectionHeader('今日提醒', Icons.today, Colors.blue),
                ...todayReminders.map((r) => _buildReminderTile(r)),
                const SizedBox(height: 16),
              ],
              // 即将到来
              if (upcomingReminders.isNotEmpty) ...[
                _buildSectionHeader('即将到来', Icons.upcoming, Colors.orange),
                ...upcomingReminders.map((r) => _buildReminderTile(r)),
                const SizedBox(height: 16),
              ],
              // 已完成
              if (completedReminders.isNotEmpty) ...[
                _buildSectionHeader('已完成', Icons.done_all, Colors.green),
                ...completedReminders.map((r) => _buildReminderTile(r)),
              ],
            ],
          );
        },
      ),
      floatingActionButton: FloatingActionButton.extended(
        onPressed: () => _showAddReminderDialog(context),
        icon: const Icon(Icons.add),
        label: const Text('新增提醒'),
      ),
    );
  }

  Widget _buildEmptyState() {
    return Center(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          Icon(Icons.notification_add, size: 80, color: Colors.grey[300]),
          const SizedBox(height: 16),
          Text(
            '暂无提醒',
            style: TextStyle(fontSize: 18, color: Colors.grey[500]),
          ),
          const SizedBox(height: 8),
          Text(
            '点击右下角按钮添加用药或日程提醒',
            style: TextStyle(color: Colors.grey[400]),
          ),
        ],
      ),
    );
  }

  Widget _buildSectionHeader(String title, IconData icon, Color color) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 8),
      child: Row(
        children: [
          Icon(icon, size: 20, color: color),
          const SizedBox(width: 8),
          Text(
            title,
            style: TextStyle(
              fontSize: 16,
              fontWeight: FontWeight.bold,
              color: color,
            ),
          ),
        ],
      ),
    );
  }

  /// 构建单条提醒卡片
  Widget _buildReminderTile(Reminder reminder) {
    final timeFormat = DateFormat('HH:mm');
    final dateFormat = DateFormat('MM/dd');

    IconData typeIcon;
    Color typeColor;
    switch (reminder.type) {
      case ReminderType.medication:
        typeIcon = Icons.medication;
        typeColor = Colors.purple;
        break;
      case ReminderType.schedule:
        typeIcon = Icons.event;
        typeColor = Colors.blue;
        break;
      case ReminderType.checkup:
        typeIcon = Icons.local_hospital;
        typeColor = Colors.red;
        break;
      case ReminderType.other:
        typeIcon = Icons.notifications;
        typeColor = Colors.grey;
        break;
    }

    return Card(
      margin: const EdgeInsets.only(bottom: 8),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(12)),
      child: Dismissible(
        key: Key(reminder.id),
        direction: DismissDirection.endToStart,
        background: Container(
          alignment: Alignment.centerRight,
          padding: const EdgeInsets.only(right: 20),
          decoration: BoxDecoration(
            color: Colors.red,
            borderRadius: BorderRadius.circular(12),
          ),
          child: const Icon(Icons.delete, color: Colors.white),
        ),
        // 滑动删除确认
        confirmDismiss: (direction) async {
          return await showDialog<bool>(
            context: context,
            builder: (ctx) => AlertDialog(
              title: const Text('确认删除'),
              content: Text('确定删除提醒「${reminder.title}」？'),
              actions: [
                TextButton(
                  onPressed: () => Navigator.pop(ctx, false),
                  child: const Text('取消'),
                ),
                TextButton(
                  onPressed: () => Navigator.pop(ctx, true),
                  child: const Text('删除', style: TextStyle(color: Colors.red)),
                ),
              ],
            ),
          );
        },
        onDismissed: (_) => _firebaseService.deleteReminder(reminder.id),
        child: ListTile(
          contentPadding:
              const EdgeInsets.symmetric(horizontal: 16, vertical: 4),
          leading: Container(
            padding: const EdgeInsets.all(8),
            decoration: BoxDecoration(
              color: typeColor.withOpacity(0.12),
              borderRadius: BorderRadius.circular(12),
            ),
            child: Icon(typeIcon, color: typeColor),
          ),
          title: Text(
            reminder.title,
            style: TextStyle(
              fontWeight: FontWeight.w600,
              decoration:
                  reminder.isCompleted ? TextDecoration.lineThrough : null,
              color: reminder.isCompleted ? Colors.grey : null,
            ),
          ),
          subtitle: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              if (reminder.description.isNotEmpty)
                Text(
                  reminder.description,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(color: Colors.grey[600], fontSize: 12),
                ),
              Row(
                children: [
                  Icon(Icons.access_time, size: 14, color: Colors.grey[400]),
                  const SizedBox(width: 4),
                  Text(
                    '${dateFormat.format(reminder.scheduledTime)} ${timeFormat.format(reminder.scheduledTime)}',
                    style: TextStyle(color: Colors.grey[500], fontSize: 12),
                  ),
                  if (reminder.isRecurring) ...[
                    const SizedBox(width: 8),
                    Icon(Icons.repeat, size: 14, color: Colors.grey[400]),
                    const SizedBox(width: 2),
                    Text(
                      reminder.recurringPattern ?? '重复',
                      style: TextStyle(color: Colors.grey[500], fontSize: 12),
                    ),
                  ],
                ],
              ),
            ],
          ),
          trailing: reminder.isCompleted
              ? const Icon(Icons.check_circle, color: Colors.green)
              : IconButton(
                  icon: const Icon(Icons.check_circle_outline),
                  color: Colors.green,
                  onPressed: () {
                    _firebaseService.completeReminder(reminder.id);
                  },
                ),
        ),
      ),
    );
  }

  /// 新增提醒对话框
  void _showAddReminderDialog(BuildContext context) {
    final titleController = TextEditingController();
    final descController = TextEditingController();
    ReminderType selectedType = ReminderType.medication;
    DateTime selectedDate = DateTime.now().add(const Duration(hours: 1));
    TimeOfDay selectedTime = TimeOfDay.fromDateTime(selectedDate);
    bool isRecurring = false;
    String recurringPattern = 'daily';

    showModalBottomSheet(
      context: context,
      isScrollControlled: true,
      shape: const RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(top: Radius.circular(20)),
      ),
      builder: (ctx) {
        return StatefulBuilder(
          builder: (context, setModalState) {
            return Padding(
              padding: EdgeInsets.only(
                left: 20,
                right: 20,
                top: 20,
                bottom: MediaQuery.of(context).viewInsets.bottom + 20,
              ),
              child: SingleChildScrollView(
                child: Column(
                  mainAxisSize: MainAxisSize.min,
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Text(
                      '新增提醒',
                      style:
                          TextStyle(fontSize: 20, fontWeight: FontWeight.bold),
                    ),
                    const SizedBox(height: 16),
                    // 提醒类型选择
                    SegmentedButton<ReminderType>(
                      segments: const [
                        ButtonSegment(
                          value: ReminderType.medication,
                          label: Text('用药'),
                          icon: Icon(Icons.medication),
                        ),
                        ButtonSegment(
                          value: ReminderType.schedule,
                          label: Text('日程'),
                          icon: Icon(Icons.event),
                        ),
                        ButtonSegment(
                          value: ReminderType.checkup,
                          label: Text('体检'),
                          icon: Icon(Icons.local_hospital),
                        ),
                      ],
                      selected: {selectedType},
                      onSelectionChanged: (set) {
                        setModalState(() => selectedType = set.first);
                      },
                    ),
                    const SizedBox(height: 16),
                    // 标题输入
                    TextField(
                      controller: titleController,
                      decoration: const InputDecoration(
                        labelText: '提醒标题',
                        hintText: '例如：服用降压药',
                        border: OutlineInputBorder(),
                        prefixIcon: Icon(Icons.title),
                      ),
                    ),
                    const SizedBox(height: 12),
                    // 描述输入
                    TextField(
                      controller: descController,
                      decoration: const InputDecoration(
                        labelText: '备注说明',
                        hintText: '例如：饭后半小时服用',
                        border: OutlineInputBorder(),
                        prefixIcon: Icon(Icons.description),
                      ),
                      maxLines: 2,
                    ),
                    const SizedBox(height: 12),
                    // 日期选择
                    ListTile(
                      leading: const Icon(Icons.calendar_today),
                      title: Text(
                        DateFormat('yyyy年MM月dd日').format(selectedDate),
                      ),
                      trailing: const Icon(Icons.arrow_forward_ios, size: 16),
                      onTap: () async {
                        final date = await showDatePicker(
                          context: context,
                          initialDate: selectedDate,
                          firstDate: DateTime.now(),
                          lastDate:
                              DateTime.now().add(const Duration(days: 365)),
                        );
                        if (date != null) {
                          setModalState(() => selectedDate = DateTime(
                                date.year,
                                date.month,
                                date.day,
                                selectedTime.hour,
                                selectedTime.minute,
                              ));
                        }
                      },
                    ),
                    // 时间选择
                    ListTile(
                      leading: const Icon(Icons.access_time),
                      title: Text(selectedTime.format(context)),
                      trailing: const Icon(Icons.arrow_forward_ios, size: 16),
                      onTap: () async {
                        final time = await showTimePicker(
                          context: context,
                          initialTime: selectedTime,
                        );
                        if (time != null) {
                          setModalState(() {
                            selectedTime = time;
                            selectedDate = DateTime(
                              selectedDate.year,
                              selectedDate.month,
                              selectedDate.day,
                              time.hour,
                              time.minute,
                            );
                          });
                        }
                      },
                    ),
                    // 重复设置
                    SwitchListTile(
                      title: const Text('重复提醒'),
                      value: isRecurring,
                      onChanged: (val) {
                        setModalState(() => isRecurring = val);
                      },
                    ),
                    if (isRecurring)
                      Padding(
                        padding: const EdgeInsets.only(left: 16),
                        child: SegmentedButton<String>(
                          segments: const [
                            ButtonSegment(
                                value: 'daily', label: Text('每日')),
                            ButtonSegment(
                                value: 'weekly', label: Text('每周')),
                            ButtonSegment(
                                value: 'monthly', label: Text('每月')),
                          ],
                          selected: {recurringPattern},
                          onSelectionChanged: (set) {
                            setModalState(
                                () => recurringPattern = set.first);
                          },
                        ),
                      ),
                    const SizedBox(height: 20),
                    // 保存按钮
                    SizedBox(
                      width: double.infinity,
                      height: 48,
                      child: ElevatedButton(
                        onPressed: () => _saveReminder(
                          context: ctx,
                          title: titleController.text,
                          description: descController.text,
                          type: selectedType,
                          scheduledTime: selectedDate,
                          isRecurring: isRecurring,
                          recurringPattern:
                              isRecurring ? recurringPattern : null,
                        ),
                        child: const Text('保存提醒'),
                      ),
                    ),
                  ],
                ),
              ),
            );
          },
        );
      },
    );
  }

  /// 保存提醒到 Firebase
  void _saveReminder({
    required BuildContext context,
    required String title,
    required String description,
    required ReminderType type,
    required DateTime scheduledTime,
    required bool isRecurring,
    String? recurringPattern,
  }) {
    if (title.trim().isEmpty) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('请输入提醒标题')),
      );
      return;
    }

    final reminder = Reminder(
      id: const Uuid().v4(),
      userId: _demoUserId,
      title: title.trim(),
      description: description.trim(),
      type: type,
      scheduledTime: scheduledTime,
      isRecurring: isRecurring,
      recurringPattern: recurringPattern,
    );

    _firebaseService.saveReminder(reminder);

    // 设置本地通知
    _notificationService.showReminderNotification(
      id: reminder.id.hashCode,
      title: '用药提醒: ${reminder.title}',
      body: reminder.description,
    );

    Navigator.pop(context);

    ScaffoldMessenger.of(this.context).showSnackBar(
      const SnackBar(content: Text('提醒已创建')),
    );
  }
}
