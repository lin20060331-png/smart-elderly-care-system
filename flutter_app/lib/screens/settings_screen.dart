/// 设置页面 - 应用配置、用户信息、通知偏好
library;

import 'package:flutter/material.dart';
import 'package:shared_preferences/shared_preferences.dart';
import '../config/app_config.dart';

class SettingsScreen extends StatefulWidget {
  const SettingsScreen({super.key});

  @override
  State<SettingsScreen> createState() => _SettingsScreenState();
}

class _SettingsScreenState extends State<SettingsScreen> {
  bool _alertNotification = true;
  bool _reminderNotification = true;
  bool _healthNotification = true;
  bool _autoTracking = true;
  int _locationInterval = AppConfig.LOCATION_UPDATE_INTERVAL;

  @override
  void initState() {
    super.initState();
    _loadSettings();
  }

  /// 从本地存储加载设置
  Future<void> _loadSettings() async {
    try {
      final prefs = await SharedPreferences.getInstance();
      setState(() {
        _alertNotification = prefs.getBool('alertNotification') ?? true;
        _reminderNotification = prefs.getBool('reminderNotification') ?? true;
        _healthNotification = prefs.getBool('healthNotification') ?? true;
        _autoTracking = prefs.getBool('autoTracking') ?? true;
        _locationInterval = prefs.getInt('locationInterval') ??
            AppConfig.LOCATION_UPDATE_INTERVAL;
      });
    } catch (e) {
      // 加载失败使用默认值
    }
  }

  /// 保存设置到本地存储
  Future<void> _saveSetting(String key, dynamic value) async {
    try {
      final prefs = await SharedPreferences.getInstance();
      if (value is bool) {
        await prefs.setBool(key, value);
      } else if (value is int) {
        await prefs.setInt(key, value);
      }
    } catch (e) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(content: Text('保存设置失败: $e')),
        );
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);

    return Scaffold(
      appBar: AppBar(title: const Text('设置')),
      body: ListView(
        children: [
          // ==================== 用户信息 ====================
          _buildSectionHeader('用户信息', Icons.person),
          ListTile(
            leading: const CircleAvatar(
              radius: 24,
              backgroundColor: Colors.green,
              child: Icon(Icons.person, color: Colors.white, size: 28),
            ),
            title: const Text('老人姓名'),
            subtitle: const Text('点击编辑用户信息'),
            trailing: const Icon(Icons.arrow_forward_ios, size: 16),
            onTap: () => _showUserInfoDialog(context),
          ),
          const Divider(),

          // ==================== 通知设置 ====================
          _buildSectionHeader('通知设置', Icons.notifications),
          SwitchListTile(
            title: const Text('紧急警报通知'),
            subtitle: const Text('跌倒检测、围栏越界、SOS 等'),
            value: _alertNotification,
            onChanged: (val) {
              setState(() => _alertNotification = val);
              _saveSetting('alertNotification', val);
            },
            secondary: const Icon(Icons.warning_amber, color: Colors.red),
          ),
          SwitchListTile(
            title: const Text('用药提醒通知'),
            subtitle: const Text('用药时间和日程提醒'),
            value: _reminderNotification,
            onChanged: (val) {
              setState(() => _reminderNotification = val);
              _saveSetting('reminderNotification', val);
            },
            secondary: const Icon(Icons.medication, color: Colors.purple),
          ),
          SwitchListTile(
            title: const Text('健康异常通知'),
            subtitle: const Text('心率、血氧异常时提醒'),
            value: _healthNotification,
            onChanged: (val) {
              setState(() => _healthNotification = val);
              _saveSetting('healthNotification', val);
            },
            secondary: const Icon(Icons.monitor_heart, color: Colors.blue),
          ),
          const Divider(),

          // ==================== 定位设置 ====================
          _buildSectionHeader('定位设置', Icons.location_on),
          SwitchListTile(
            title: const Text('自动定位追踪'),
            subtitle: const Text('后台持续更新位置信息'),
            value: _autoTracking,
            onChanged: (val) {
              setState(() => _autoTracking = val);
              _saveSetting('autoTracking', val);
            },
            secondary: const Icon(Icons.gps_fixed, color: Colors.green),
          ),
          ListTile(
            leading: const Icon(Icons.timer, color: Colors.orange),
            title: const Text('定位更新间隔'),
            subtitle: Text('每 $_locationInterval 秒更新一次'),
            trailing: DropdownButton<int>(
              value: _locationInterval,
              underline: const SizedBox(),
              items: const [
                DropdownMenuItem(value: 10, child: Text('10秒')),
                DropdownMenuItem(value: 30, child: Text('30秒')),
                DropdownMenuItem(value: 60, child: Text('1分钟')),
                DropdownMenuItem(value: 300, child: Text('5分钟')),
              ],
              onChanged: (val) {
                if (val != null) {
                  setState(() => _locationInterval = val);
                  _saveSetting('locationInterval', val);
                }
              },
            ),
          ),
          const Divider(),

          // ==================== 紧急联系人 ====================
          _buildSectionHeader('紧急联系人', Icons.contact_phone),
          ListTile(
            leading: const Icon(Icons.person_add, color: Colors.teal),
            title: const Text('管理紧急联系人'),
            subtitle: const Text('添加、编辑家属联系方式'),
            trailing: const Icon(Icons.arrow_forward_ios, size: 16),
            onTap: () => _showEmergencyContactDialog(context),
          ),
          const Divider(),

          // ==================== 关于 ====================
          _buildSectionHeader('关于', Icons.info),
          ListTile(
            leading: const Icon(Icons.info_outline, color: Colors.grey),
            title: const Text('应用版本'),
            subtitle: const Text(AppConfig.APP_VERSION),
          ),
          ListTile(
            leading: const Icon(Icons.privacy_tip, color: Colors.grey),
            title: const Text('隐私政策'),
            trailing: const Icon(Icons.arrow_forward_ios, size: 16),
            onTap: () {},
          ),
          ListTile(
            leading: const Icon(Icons.description, color: Colors.grey),
            title: const Text('用户协议'),
            trailing: const Icon(Icons.arrow_forward_ios, size: 16),
            onTap: () {},
          ),
          const SizedBox(height: 32),
        ],
      ),
    );
  }

  /// 构建分组标题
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

  /// 用户信息编辑对话框
  void _showUserInfoDialog(BuildContext context) {
    final nameController = TextEditingController(text: '张爷爷');
    final ageController = TextEditingController(text: '78');
    final phoneController = TextEditingController(text: '13800138000');

    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('编辑用户信息'),
        content: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              TextField(
                controller: nameController,
                decoration: const InputDecoration(
                  labelText: '姓名',
                  border: OutlineInputBorder(),
                ),
              ),
              const SizedBox(height: 12),
              TextField(
                controller: ageController,
                keyboardType: TextInputType.number,
                decoration: const InputDecoration(
                  labelText: '年龄',
                  border: OutlineInputBorder(),
                ),
              ),
              const SizedBox(height: 12),
              TextField(
                controller: phoneController,
                keyboardType: TextInputType.phone,
                decoration: const InputDecoration(
                  labelText: '电话',
                  border: OutlineInputBorder(),
                ),
              ),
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
              Navigator.pop(ctx);
              ScaffoldMessenger.of(context).showSnackBar(
                const SnackBar(content: Text('用户信息已更新')),
              );
            },
            child: const Text('保存'),
          ),
        ],
      ),
    );
  }

  /// 紧急联系人管理对话框
  void _showEmergencyContactDialog(BuildContext context) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('紧急联系人'),
        content: SingleChildScrollView(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              ListTile(
                leading: const CircleAvatar(child: Text('子')),
                title: const Text('张小明（儿子）'),
                subtitle: const Text('13912345678'),
                trailing: IconButton(
                  icon: const Icon(Icons.edit),
                  onPressed: () {},
                ),
              ),
              ListTile(
                leading: const CircleAvatar(child: Text('女')),
                title: const Text('张小红（女儿）'),
                subtitle: const Text('13987654321'),
                trailing: IconButton(
                  icon: const Icon(Icons.edit),
                  onPressed: () {},
                ),
              ),
              const Divider(),
              TextButton.icon(
                onPressed: () {},
                icon: const Icon(Icons.add),
                label: const Text('添加联系人'),
              ),
            ],
          ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('关闭'),
          ),
        ],
      ),
    );
  }
}
