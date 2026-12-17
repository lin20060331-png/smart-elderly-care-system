/// 設定頁：長者基本資料、緊急聯絡人、裝置與 App 資訊
///
/// 長者資料存在 Firestore `users/{ELDER_ID}`，只有負責的照護者能讀寫。
/// 讀寫失敗（權限不足、離線）時只跳錯誤提示，畫面照常顯示。
library;

import 'package:flutter/material.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/auth_service.dart';
import '../services/firebase_service.dart';

class SettingsScreen extends StatefulWidget {
  const SettingsScreen({super.key});

  @override
  State<SettingsScreen> createState() => _SettingsScreenState();
}

class _SettingsScreenState extends State<SettingsScreen> {
  final FirebaseService _firebaseService = FirebaseService();

  UserData? _elder;
  bool _isLoading = true;
  String? _loadError;

  @override
  void initState() {
    super.initState();
    _loadElder();
  }

  /// 讀取長者基本資料（users/{ELDER_ID}）
  Future<void> _loadElder() async {
    setState(() {
      _isLoading = true;
      _loadError = null;
    });
    try {
      final elder = await _firebaseService.getUser(AppConfig.ELDER_ID);
      if (!mounted) return;
      setState(() {
        _elder = elder;
        _isLoading = false;
      });
    } catch (e) {
      debugPrint('讀取長者資料失敗: $e');
      if (!mounted) return;
      setState(() {
        _isLoading = false;
        _loadError = '無法讀取長者資料，請確認網路連線與登入狀態';
      });
    }
  }

  /// 綁定失敗時重新用配對碼申請，成功後重新讀取長者資料
  Future<void> _retryBinding() async {
    final messenger = ScaffoldMessenger.of(context);
    final error = await AuthService().signInAndRegister();
    if (!mounted) return;
    messenger.showSnackBar(
      SnackBar(content: Text(error == null ? '已綁定長者' : '綁定失敗：$error')),
    );
    if (error == null) {
      await _loadElder();
    } else {
      setState(() {});
    }
  }

  @override
  Widget build(BuildContext context) {
    final elder = _elder;
    final name = elder?.name ?? '';
    final age = elder?.age ?? 0;
    final phone = elder?.phone ?? '';
    final contactName = elder?.emergencyContact ?? '';
    final contactPhone = elder?.emergencyPhone ?? '';

    return Scaffold(
      appBar: AppBar(title: const Text('設定')),
      body: RefreshIndicator(
        onRefresh: _loadElder,
        child: ListView(
          physics: const AlwaysScrollableScrollPhysics(),
          children: [
            // 長者資料
            _buildSectionHeader('長者資料', Icons.person),
            if (_isLoading)
              const Padding(
                padding: EdgeInsets.all(16),
                child: Center(child: CircularProgressIndicator()),
              )
            else ...[
              if (_loadError != null)
                ListTile(
                  leading: const Icon(Icons.error_outline, color: Colors.red),
                  title: Text(_loadError!),
                  trailing: TextButton(
                    onPressed: _loadElder,
                    child: const Text('重試'),
                  ),
                ),
              ListTile(
                leading: const CircleAvatar(
                  radius: 24,
                  backgroundColor: Colors.green,
                  child: Icon(Icons.person, color: Colors.white, size: 28),
                ),
                title: Text(name.isNotEmpty ? name : '尚未設定長者姓名'),
                subtitle: Text(
                  name.isNotEmpty
                      ? [
                          if (age > 0) '$age 歲',
                          if (phone.isNotEmpty) phone,
                        ].join('　')
                      : '點選以編輯長者資料',
                ),
                trailing: const Icon(Icons.arrow_forward_ios, size: 16),
                onTap: _loadError == null
                    ? () => _showElderInfoDialog(context)
                    : null,
              ),
            ],
            const Divider(),

            // 緊急聯絡人
            _buildSectionHeader('緊急聯絡人', Icons.contact_phone),
            ListTile(
              leading: const Icon(Icons.contact_emergency, color: Colors.teal),
              title: Text(
                  contactName.isNotEmpty ? contactName : '尚未設定緊急聯絡人'),
              subtitle: Text(
                  contactPhone.isNotEmpty ? contactPhone : '可在長者資料中編輯'),
              trailing: const Icon(Icons.arrow_forward_ios, size: 16),
              onTap: !_isLoading && _loadError == null
                  ? () => _showElderInfoDialog(context)
                  : null,
            ),
            const Divider(),

            // 監測說明
            _buildSectionHeader('監測與通知', Icons.notifications),
            ListTile(
              leading: const Icon(Icons.monitor_heart, color: Colors.blue),
              title: const Text('健康異常判定標準'),
              subtitle: Text(
                '心率低於 ${AppConfig.HEART_RATE_MIN} 或高於 '
                '${AppConfig.HEART_RATE_MAX} bpm、血氧低於 '
                '${AppConfig.SPO2_MIN.toStringAsFixed(0)}% 時發出警報',
              ),
            ),
            const ListTile(
              leading: Icon(Icons.gps_fixed, color: Colors.green),
              title: Text('定位與安全圍欄'),
              subtitle: Text('長者位置來自穿戴裝置 GPS，越界判斷由雲端執行，'
                  '僅在離開圍欄時通知'),
            ),
            const ListTile(
              leading: Icon(Icons.notifications_active, color: Colors.orange),
              title: Text('推播通知'),
              subtitle: Text('如需關閉通知，請至手機系統設定調整本 App 的通知權限'),
            ),
            const Divider(),

            // 關於
            _buildSectionHeader('關於', Icons.info),
            const ListTile(
              leading: Icon(Icons.elderly, color: Colors.grey),
              title: Text('長者 ID'),
              subtitle: Text(AppConfig.ELDER_ID),
            ),
            ListTile(
              leading: const Icon(Icons.badge_outlined, color: Colors.grey),
              title: const Text('照護者 ID'),
              subtitle: Text(AuthService().uid ?? '尚未登入'),
            ),
            ListTile(
              leading: Icon(
                AuthService().bindError == null ? Icons.link : Icons.link_off,
                color: AuthService().bindError == null
                    ? Colors.green
                    : Colors.red,
              ),
              title: const Text('長者綁定'),
              subtitle: Text(AuthService().bindError ?? '已綁定'),
              trailing: AuthService().bindError == null
                  ? null
                  : TextButton(
                      onPressed: _retryBinding,
                      child: const Text('重試'),
                    ),
            ),
            const ListTile(
              leading: Icon(Icons.info_outline, color: Colors.grey),
              title: Text('應用程式版本'),
              subtitle: Text('${AppConfig.APP_NAME} ${AppConfig.APP_VERSION}'),
            ),
            const SizedBox(height: 32),
          ],
        ),
      ),
    );
  }

  Widget _buildSectionHeader(String title, IconData icon) {
    return Padding(
      padding: const EdgeInsets.fromLTRB(16, 16, 16, 4),
      child: Row(
        children: [
          Icon(icon, size: 18, color: Colors.grey[600]),
          const SizedBox(width: 8),
          Text(
            title,
            style: TextStyle(
              fontSize: 13,
              fontWeight: FontWeight.bold,
              color: Colors.grey[600],
            ),
          ),
        ],
      ),
    );
  }

  /// 長者資料（含緊急聯絡人）編輯對話框
  void _showElderInfoDialog(BuildContext context) {
    final current = _elder;
    final nameController = TextEditingController(text: current?.name ?? '');
    final ageController = TextEditingController(
      text: (current != null && current.age > 0) ? '${current.age}' : '',
    );
    final phoneController = TextEditingController(text: current?.phone ?? '');
    final contactController =
        TextEditingController(text: current?.emergencyContact ?? '');
    final contactPhoneController =
        TextEditingController(text: current?.emergencyPhone ?? '');

    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('編輯長者資料'),
        content: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              _buildField(nameController, '姓名'),
              _buildField(ageController, '年齡', TextInputType.number),
              _buildField(phoneController, '電話', TextInputType.phone),
              _buildField(contactController, '緊急聯絡人姓名'),
              _buildField(
                  contactPhoneController, '緊急聯絡人電話', TextInputType.phone),
            ],
          ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('取消'),
          ),
          ElevatedButton(
            onPressed: () {
              final updated = UserData(
                uid: AppConfig.ELDER_ID,
                name: nameController.text.trim(),
                age: int.tryParse(ageController.text.trim()) ?? 0,
                phone: phoneController.text.trim(),
                emergencyContact: contactController.text.trim(),
                emergencyPhone: contactPhoneController.text.trim(),
                avatarUrl: current?.avatarUrl,
                createdAt: current?.createdAt,
              );
              Navigator.pop(ctx);
              _saveElder(updated);
            },
            child: const Text('儲存'),
          ),
        ],
      ),
    );
  }

  Widget _buildField(TextEditingController controller, String label,
      [TextInputType? keyboardType]) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 12),
      child: TextField(
        controller: controller,
        keyboardType: keyboardType,
        decoration: InputDecoration(
          labelText: label,
          border: const OutlineInputBorder(),
        ),
      ),
    );
  }

  /// 寫入 users/{ELDER_ID}；失敗時保留原畫面並提示
  Future<void> _saveElder(UserData updated) async {
    final messenger = ScaffoldMessenger.of(context);
    try {
      await _firebaseService.saveUser(updated);
      if (!mounted) return;
      setState(() => _elder = updated);
      messenger.showSnackBar(const SnackBar(content: Text('長者資料已更新')));
    } catch (e) {
      debugPrint('儲存長者資料失敗: $e');
      messenger.showSnackBar(
        const SnackBar(content: Text('儲存失敗，請確認網路連線與存取權限')),
      );
    }
  }
}
