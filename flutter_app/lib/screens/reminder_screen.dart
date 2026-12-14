/// 用藥與行程提醒管理頁面
library;

import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'package:uuid/uuid.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';

class ReminderScreen extends StatefulWidget {
  const ReminderScreen({super.key});

  @override
  State<ReminderScreen> createState() => _ReminderScreenState();
}

class _ReminderScreenState extends State<ReminderScreen> {
  final FirebaseService _firebaseService = FirebaseService();

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('用藥與行程提醒'),
        actions: [
          IconButton(
            onPressed: () => _showAddReminderDialog(context),
            icon: const Icon(Icons.add),
            tooltip: '新增提醒',
          ),
        ],
      ),
      body: StreamBuilder<List<Reminder>>(
        stream: _firebaseService.streamReminders(AppConfig.ELDER_ID),
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator());
          }

          if (snapshot.hasError) {
            return Center(child: Text('載入失敗: ${snapshot.error}'));
          }

          final reminders = snapshot.data ?? [];

          if (reminders.isEmpty) {
            return _buildEmptyState();
          }

          // 依日期分組：今日、之後、已完成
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
              // 即將到來
              if (upcomingReminders.isNotEmpty) ...[
                _buildSectionHeader('即將到來', Icons.upcoming, Colors.orange),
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
            '目前沒有提醒',
            style: TextStyle(fontSize: 18, color: Colors.grey[500]),
          ),
          const SizedBox(height: 8),
          Text(
            '擊擊右下角按鈕新增用藥或行程提醒',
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

  /// 建立單則提醒卡片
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
        // 滑動刪除前先確認
        confirmDismiss: (direction) async {
          return await showDialog<bool>(
            context: context,
            builder: (ctx) => AlertDialog(
              title: const Text('確認刪除'),
              content: Text('確定刪除提醒「${reminder.title}」？'),
              actions: [
                TextButton(
                  onPressed: () => Navigator.pop(ctx, false),
                  child: const Text('取消'),
                ),
                TextButton(
                  onPressed: () => Navigator.pop(ctx, true),
                  child: const Text('刪除', style: TextStyle(color: Colors.red)),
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
                      const {
                            'daily': '每日',
                            'weekly': '每週',
                            'monthly': '每月',
                          }[reminder.recurringPattern] ??
                          '重複',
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

  /// 新增提醒表單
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
                    // 提醒類型選擇
                    SegmentedButton<ReminderType>(
                      segments: const [
                        ButtonSegment(
                          value: ReminderType.medication,
                          label: Text('用藥'),
                          icon: Icon(Icons.medication),
                        ),
                        ButtonSegment(
                          value: ReminderType.schedule,
                          label: Text('行程'),
                          icon: Icon(Icons.event),
                        ),
                        ButtonSegment(
                          value: ReminderType.checkup,
                          label: Text('健檢'),
                          icon: Icon(Icons.local_hospital),
                        ),
                      ],
                      selected: {selectedType},
                      onSelectionChanged: (set) {
                        setModalState(() => selectedType = set.first);
                      },
                    ),
                    const SizedBox(height: 16),
                    // 標題輸入
                    TextField(
                      controller: titleController,
                      decoration: const InputDecoration(
                        labelText: '提醒標題',
                        hintText: '例如：服用降壓藥',
                        border: OutlineInputBorder(),
                        prefixIcon: Icon(Icons.title),
                      ),
                    ),
                    const SizedBox(height: 12),
                    // 描述輸入
                    TextField(
                      controller: descController,
                      decoration: const InputDecoration(
                        labelText: '備註說明',
                        hintText: '例如：飯後半小時服用',
                        border: OutlineInputBorder(),
                        prefixIcon: Icon(Icons.description),
                      ),
                      maxLines: 2,
                    ),
                    const SizedBox(height: 12),
                    // 日期選擇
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
                    // 時間選擇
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
                    // 重複設定
                    SwitchListTile(
                      title: const Text('重複提醒'),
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
                                value: 'weekly', label: Text('每週')),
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
                    // 儲存按鈕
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
                        child: const Text('儲存提醒'),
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

  /// 儲存提醒到 Firestore
  Future<void> _saveReminder({
    required BuildContext context,
    required String title,
    required String description,
    required ReminderType type,
    required DateTime scheduledTime,
    required bool isRecurring,
    String? recurringPattern,
  }) async {
    if (title.trim().isEmpty) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('請輸入提醒標題')),
      );
      return;
    }

    final reminder = Reminder(
      id: const Uuid().v4(),
      userId: AppConfig.ELDER_ID,
      title: title.trim(),
      description: description.trim(),
      type: type,
      scheduledTime: scheduledTime,
      isRecurring: isRecurring,
      recurringPattern: recurringPattern,
    );

    // 只寫入 Firestore；依排定時間發出本機通知（zonedSchedule）尚未實作，
    // 因此不在建立當下顯示通知，以免時間擊錯誤。
    final messenger = ScaffoldMessenger.of(this.context);
    Navigator.pop(context);

    try {
      await _firebaseService.saveReminder(reminder);
      messenger.showSnackBar(
        const SnackBar(content: Text('提醒已建立')),
      );
    } catch (e) {
      messenger.showSnackBar(SnackBar(content: Text('儲存提醒失敗：$e')));
    }
  }
}
