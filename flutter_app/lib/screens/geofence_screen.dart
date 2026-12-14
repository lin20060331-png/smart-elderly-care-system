/// 地理圍欄管理頁面 - 新增、編輯、刪除安全區域
///
/// 圍欄只寫入 Firestore `geofences`；越界判斷由 Cloud Functions
/// 依 ESP32 回傳的長者 GPS 位置執行，並僅在「圍欄內 → 圍欄外」時發出警報。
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

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('安全圍欄管理'),
        actions: [
          IconButton(
            onPressed: () => _showAddGeofenceSheet(context),
            icon: const Icon(Icons.add_location_alt),
            tooltip: '新增圍欄',
          ),
        ],
      ),
      body: StreamBuilder<List<GeofenceData>>(
        stream: _firebaseService.streamGeofences(AppConfig.ELDER_ID),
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
                    '尚未設定安全圍欄',
                    style: TextStyle(fontSize: 18, color: Colors.grey[500]),
                  ),
                  const SizedBox(height: 8),
                  Text(
                    '設定安全圍欄後，長者離開區域時將自動發出警報',
                    style: TextStyle(color: Colors.grey[400]),
                  ),
                  const SizedBox(height: 24),
                  ElevatedButton.icon(
                    onPressed: () => _showAddGeofenceSheet(context),
                    icon: const Icon(Icons.add),
                    label: const Text('新增圍欄'),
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

  /// 圍欄列表項
  Widget _buildGeofenceTile(GeofenceData fence) {
    return Card(
      margin: const EdgeInsets.only(bottom: 12),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
      child: Column(
        children: [
          // 圍欄地圖預覽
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
          // 圍欄資訊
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
                            '半徑：${fence.radiusMeters.toInt()} 公尺',
                            style: TextStyle(
                              color: Colors.grey[600],
                              fontSize: 13,
                            ),
                          ),
                          Text(
                            '座標：${fence.centerLatitude.toStringAsFixed(4)}, ${fence.centerLongitude.toStringAsFixed(4)}',
                            style: TextStyle(
                              color: Colors.grey[500],
                              fontSize: 12,
                            ),
                          ),
                        ],
                      ),
                    ),
                    // 啟用/停用開關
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
                          fence.isActive ? '已啟用' : '已停用',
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
                // 操作按鈕行
                Row(
                  mainAxisAlignment: MainAxisAlignment.end,
                  children: [
                    TextButton.icon(
                      onPressed: () => _showEditGeofenceSheet(context, fence),
                      icon: const Icon(Icons.edit, size: 18),
                      label: const Text('編輯'),
                    ),
                    TextButton.icon(
                      onPressed: () => _confirmDelete(context, fence),
                      icon: const Icon(Icons.delete, size: 18),
                      label: const Text('刪除'),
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

  /// 依半徑計算合適的縮放等級
  double _calculateZoomLevel(double radiusMeters) {
    if (radiusMeters <= 100) return 17;
    if (radiusMeters <= 500) return 15;
    if (radiusMeters <= 1000) return 14;
    if (radiusMeters <= 3000) return 12;
    return 11;
  }

  /// 新增圍欄（底部表單）
  void _showAddGeofenceSheet(BuildContext context) {
    _showGeofenceForm(context, null);
  }

  /// 編輯圍欄
  void _showEditGeofenceSheet(BuildContext context, GeofenceData fence) {
    _showGeofenceForm(context, fence);
  }

  /// 圍欄表單（新增/編輯共用）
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
                      existing != null ? '編輯圍欄' : '新增安全圍欄',
                      style: const TextStyle(
                        fontSize: 20,
                        fontWeight: FontWeight.bold,
                      ),
                    ),
                    const SizedBox(height: 16),
                    TextField(
                      controller: nameController,
                      decoration: const InputDecoration(
                        labelText: '圍欄名稱',
                        hintText: '例如：住家社區',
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
                              labelText: '緯度',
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
                              labelText: '經度',
                              border: OutlineInputBorder(),
                            ),
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 8),
                    // 快速填入座標
                    Wrap(
                      spacing: 8,
                      children: [
                        TextButton.icon(
                          onPressed: () async {
                            final location = await _firebaseService
                                .streamLatestLocation(AppConfig.ELDER_ID)
                                .first;
                            if (location != null) {
                              latController.text =
                                  location.latitude.toStringAsFixed(6);
                              lngController.text =
                                  location.longitude.toStringAsFixed(6);
                            } else if (mounted) {
                              ScaffoldMessenger.of(this.context).showSnackBar(
                                const SnackBar(content: Text('尚無長者位置資料')),
                              );
                            }
                          },
                          icon: const Icon(Icons.person_pin_circle, size: 18),
                          label: const Text('使用長者最新位置'),
                        ),
                        TextButton.icon(
                          onPressed: () async {
                            final position =
                                await _locationService.getCurrentPosition();
                            if (position != null) {
                              latController.text =
                                  position.latitude.toStringAsFixed(6);
                              lngController.text =
                                  position.longitude.toStringAsFixed(6);
                            } else if (mounted) {
                              ScaffoldMessenger.of(this.context).showSnackBar(
                                const SnackBar(content: Text('無法取得本機位置，請確認定位權限')),
                              );
                            }
                          },
                          icon: const Icon(Icons.my_location, size: 18),
                          label: const Text('使用本機位置'),
                        ),
                      ],
                    ),
                    const SizedBox(height: 12),
                    // 半徑滑桿
                    Text('安全半徑：${radius.toInt()} 公尺'),
                    Slider(
                      value: radius,
                      min: AppConfig.MIN_GEOFENCE_RADIUS,
                      max: AppConfig.MAX_GEOFENCE_RADIUS,
                      divisions: 99,
                      label: '${radius.toInt()} 公尺',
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
                            existing: existing,
                            name: nameController.text,
                            lat: double.tryParse(latController.text),
                            lng: double.tryParse(lngController.text),
                            radius: radius,
                          );
                        },
                        child: Text(existing != null ? '儲存修改' : '建立圍欄'),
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

  /// 儲存圍欄資料
  Future<void> _saveGeofence({
    required BuildContext context,
    GeofenceData? existing,
    required String name,
    required double? lat,
    required double? lng,
    required double radius,
  }) async {
    if (name.trim().isEmpty) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('請輸入圍欄名稱')),
      );
      return;
    }
    if (lat == null ||
        lng == null ||
        lat < -90 ||
        lat > 90 ||
        lng < -180 ||
        lng > 180) {
      ScaffoldMessenger.of(this.context).showSnackBar(
        const SnackBar(content: Text('請輸入有效的座標')),
      );
      return;
    }

    // 編輯時保留原本的啟用狀態與建立時間
    final fence = existing != null
        ? existing.copyWith(
            name: name.trim(),
            centerLatitude: lat,
            centerLongitude: lng,
            radiusMeters: radius,
          )
        : GeofenceData(
            id: const Uuid().v4(),
            userId: AppConfig.ELDER_ID,
            name: name.trim(),
            centerLatitude: lat,
            centerLongitude: lng,
            radiusMeters: radius,
          );

    final messenger = ScaffoldMessenger.of(this.context);
    Navigator.pop(context);
    try {
      await _firebaseService.saveGeofence(fence);
      messenger.showSnackBar(
        SnackBar(content: Text(existing != null ? '圍欄已更新' : '圍欄已建立')),
      );
    } catch (e) {
      messenger.showSnackBar(SnackBar(content: Text('儲存失敗：$e')));
    }
  }

  /// 刪除確認對話框
  void _confirmDelete(BuildContext context, GeofenceData fence) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('確認刪除'),
        content: Text('確定刪除安全圍欄「${fence.name}」？\n刪除後將不再監控該區域。'),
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
                const SnackBar(content: Text('圍欄已刪除')),
              );
            },
            style: TextButton.styleFrom(foregroundColor: Colors.red),
            child: const Text('刪除'),
          ),
        ],
      ),
    );
  }
}
