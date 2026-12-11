/// 地理围栏管理页面 - 添加、编辑、删除安全区域
library;

import 'package:flutter/material.dart';
import 'package:google_maps_flutter/google_maps_flutter.dart';
import 'package:uuid/uuid.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../services/location_service.dart';

class GeofenceScreen extends StatefulWidget {
  const GeofenceScreen({super.key});

  @override
  State<GeofenceScreen> createState() => _GeofenceScreenState();
}

class _GeofenceScreenState extends State<GeofenceScreen> {
  final FirebaseService _firebaseService = FirebaseService();
  final LocationService _locationService = LocationService();
  static const String _demoUserId = 'demo_user_001';

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('安全围栏管理'),
        actions: [
          IconButton(
            onPressed: () => _showAddGeofenceSheet(context),
            icon: const Icon(Icons.add_location_alt),
            tooltip: '新增围栏',
          ),
        ],
      ),
      body: StreamBuilder<List<GeofenceData>>(
        stream: _firebaseService.streamGeofences(_demoUserId),
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator());
          }

          final geofences = snapshot.data ?? [];

          if (geofences.isEmpty) {
            return Center(
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Icon(Icons.fence, size: 80, color: Colors.grey[300]),
                  const SizedBox(height: 16),
                  Text(
                    '暂未设置安全围栏',
                    style: TextStyle(fontSize: 18, color: Colors.grey[500]),
                  ),
                  const SizedBox(height: 8),
                  Text(
                    '设置安全围栏后，老人离开区域时将自动告警',
                    style: TextStyle(color: Colors.grey[400]),
                  ),
                  const SizedBox(height: 24),
                  ElevatedButton.icon(
                    onPressed: () => _showAddGeofenceSheet(context),
                    icon: const Icon(Icons.add),
                    label: const Text('添加围栏'),
                  ),
                ],
              ),
            );
          }

          return ListView.builder(
            padding: const EdgeInsets.all(16),
            itemCount: geofences.length,
            itemBuilder: (context, index) {
              final fence = geofences[index];
              return _buildGeofenceTile(fence);
            },
          );
        },
      ),
      floatingActionButton: FloatingActionButton(
        onPressed: () => _showAddGeofenceSheet(context),
        child: const Icon(Icons.add_location_alt),
      ),
    );
  }

  /// 围栏列表项
  Widget _buildGeofenceTile(GeofenceData fence) {
    return Card(
      margin: const EdgeInsets.only(bottom: 12),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: Column(
        children: [
          // 围栏地图预览
          ClipRRect(
            borderRadius: const BorderRadius.vertical(top: Radius.circular(16)),
            child: SizedBox(
              height: 150,
              child: GoogleMap(
                initialCameraPosition: CameraPosition(
                  target:
                      LatLng(fence.centerLatitude, fence.centerLongitude),
                  zoom: _calculateZoomLevel(fence.radiusMeters),
                ),
                circles: {
                  Circle(
                    circleId: CircleId(fence.id),
                    center:
                        LatLng(fence.centerLatitude, fence.centerLongitude),
                    radius: fence.radiusMeters,
                    fillColor: fence.isActive
                        ? Colors.green.withOpacity(0.2)
                        : Colors.grey.withOpacity(0.2),
                    strokeColor: fence.isActive ? Colors.green : Colors.grey,
                    strokeWidth: 2,
                  ),
                },
                markers: {
                  Marker(
                    markerId: MarkerId(fence.id),
                    position:
                        LatLng(fence.centerLatitude, fence.centerLongitude),
                  ),
                },
                zoomControlsEnabled: false,
                scrollGesturesEnabled: false,
                rotateGesturesEnabled: false,
                tiltGesturesEnabled: false,
                myLocationButtonEnabled: false,
                liteModeEnabled: true,
              ),
            ),
          ),
          // 围栏信息
          Padding(
            padding: const EdgeInsets.all(16),
            child: Column(
              children: [
                Row(
                  children: [
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            fence.name,
                            style: const TextStyle(
                              fontSize: 16,
                              fontWeight: FontWeight.bold,
                            ),
                          ),
                          const SizedBox(height: 4),
                          Text(
                            '半径: ${fence.radiusMeters.toInt()} 米',
                            style: TextStyle(
                              color: Colors.grey[600],
                              fontSize: 13,
                            ),
                          ),
                          Text(
                            '坐标: ${fence.centerLatitude.toStringAsFixed(4)}, ${fence.centerLongitude.toStringAsFixed(4)}',
                            style: TextStyle(
                              color: Colors.grey[500],
                              fontSize: 12,
                            ),
                          ),
                        ],
                      ),
                    ),
                    // 激活/停用开关
                    Column(
                      children: [
                        Switch(
                          value: fence.isActive,
                          onChanged: (value) {
                            _firebaseService.toggleGeofence(
                                fence.id, value);
                          },
                          activeColor: Colors.green,
                        ),
                        Text(
                          fence.isActive ? '已激活' : '已停用',
                          style: TextStyle(
                            fontSize: 11,
                            color: fence.isActive
                                ? Colors.green
                                : Colors.grey,
                          ),
                        ),
                      ],
                    ),
                  ],
                ),
                const SizedBox(height: 8),
                // 操作按钮行
                Row(
                  mainAxisAlignment: MainAxisAlignment.end,
                  children: [
                    TextButton.icon(
                      onPressed: () => _showEditGeofenceSheet(context, fence),
                      icon: const Icon(Icons.edit, size: 18),
                      label: const Text('编辑'),
                    ),
                    TextButton.icon(
                      onPressed: () => _confirmDelete(context, fence),
                      icon: const Icon(Icons.delete, size: 18),
                      label: const Text('删除'),
                      style: TextButton.styleFrom(foregroundColor: Colors.red),
                    ),
                  ],
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  /// 根据半径计算合适的缩放级别
  double _calculateZoomLevel(double radiusMeters) {
    if (radiusMeters <= 100) return 17;
    if (radiusMeters <= 500) return 15;
    if (radiusMeters <= 1000) return 14;
    if (radiusMeters <= 3000) return 12;
    return 11;
  }

  /// 新增围栏底部弹出表单
  void _showAddGeofenceSheet(BuildContext context) {
    _showGeofenceForm(context, null);
  }

  /// 编辑围栏
  void _showEditGeofenceSheet(BuildContext context, GeofenceData fence) {
    _showGeofenceForm(context, fence);
  }

  /// 围栏表单（新增/编辑共用）
  void _showGeofenceForm(BuildContext context, GeofenceData? existing) {
    final nameController =
        TextEditingController(text: existing?.name ?? '');
    final latController = TextEditingController(
      text: existing?.centerLatitude.toString() ?? '',
    );
    final lngController = TextEditingController(
      text: existing?.centerLongitude.toString() ?? '',
    );
    double radius = existing?.radiusMeters ?? AppConfig.DEFAULT_GEOFENCE_RADIUS;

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
                    Text(
                      existing != null ? '编辑围栏' : '新增安全围栏',
                      style: const TextStyle(
                        fontSize: 20,
                        fontWeight: FontWeight.bold,
                      ),
                    ),
                    const SizedBox(height: 16),
                    TextField(
                      controller: nameController,
                      decoration: const InputDecoration(
                        labelText: '围栏名称',
                        hintText: '例如：家（小区）',
                        border: OutlineInputBorder(),
                        prefixIcon: Icon(Icons.label),
                      ),
                    ),
                    const SizedBox(height: 12),
                    Row(
                      children: [
                        Expanded(
                          child: TextField(
                            controller: latController,
                            keyboardType: TextInputType.number,
                            decoration: const InputDecoration(
                              labelText: '纬度',
                              border: OutlineInputBorder(),
                            ),
                          ),
                        ),
                        const SizedBox(width: 12),
                        Expanded(
                          child: TextField(
                            controller: lngController,
                            keyboardType: TextInputType.number,
                            decoration: const InputDecoration(
                              labelText: '经度',
                              border: OutlineInputBorder(),
                            ),
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 8),
                    // 使用当前位置按钮
                    TextButton.icon(
                      onPressed: () async {
                        final position =
                            await _locationService.getCurrentPosition();
                        if (position != null) {
                          latController.text =
                              position.latitude.toStringAsFixed(6);
                          lngController.text =
                              position.longitude.toStringAsFixed(6);
                        }
                      },
                      icon: const Icon(Icons.my_location, size: 18),
                      label: const Text('使用当前位置'),
                    ),
                    const SizedBox(height: 12),
                    // 半径滑块
                    Text('安全半径: ${radius.toInt()} 米'),
                    Slider(
                      value: radius,
                      min: AppConfig.MIN_GEOFENCE_RADIUS,
                      max: AppConfig.MAX_GEOFENCE_RADIUS,
                      divisions: 99,
                      label: '${radius.toInt()} 米',
                      onChanged: (val) {
                        setModalState(() => radius = val);
                      },
                    ),
                    const SizedBox(height: 20),
                    SizedBox(
                      width: double.infinity,
                      height: 48,
                      child: ElevatedButton(
                        onPressed: () {
                          _saveGeofence(
                            context: ctx,
                            existingId: existing?.id,
                            name: nameController.text,
                            lat: double.tryParse(latController.text),
                            lng: double.tryParse(lngController.text),
                            radius: radius,
                          );
                        },
                        child: Text(existing != null ? '保存修改' : '创建围栏'),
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

  /// 保存围栏数据
  void _saveGeofence({
    required BuildContext context,
    String? existingId,
    required String name,
    required double? lat,
    required double? lng,
    required double radius,
  }) {
    if (name.trim().isEmpty) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('请输入围栏名称')),
      );
      return;
    }
    if (lat == null || lng == null) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('请输入有效的坐标')),
      );
      return;
    }

    final fence = GeofenceData(
      id: existingId ?? const Uuid().v4(),
      userId: _demoUserId,
      name: name.trim(),
      centerLatitude: lat,
      centerLongitude: lng,
      radiusMeters: radius,
    );

    _firebaseService.saveGeofence(fence);
    Navigator.pop(context);

    ScaffoldMessenger.of(this.context).showSnackBar(
      SnackBar(content: Text(existingId != null ? '围栏已更新' : '围栏已创建')),
    );
  }

  /// 删除确认对话框
  void _confirmDelete(BuildContext context, GeofenceData fence) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('确认删除'),
        content: Text('确定删除安全围栏「${fence.name}」？\n删除后将不再监测该区域。'),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('取消'),
          ),
          TextButton(
            onPressed: () {
              Navigator.pop(ctx);
              _firebaseService.deleteGeofence(fence.id);
              ScaffoldMessenger.of(context).showSnackBar(
                const SnackBar(content: Text('围栏已删除')),
              );
            },
            style: TextButton.styleFrom(foregroundColor: Colors.red),
            child: const Text('删除'),
          ),
        ],
      ),
    );
  }
}
