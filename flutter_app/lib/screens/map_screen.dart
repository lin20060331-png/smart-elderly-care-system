/// 地图页面 - Google Maps 实时定位与围栏展示
library;

import 'dart:async';
import 'package:flutter/material.dart';
import 'package:google_maps_flutter/google_maps_flutter.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../services/location_service.dart';

class MapScreen extends StatefulWidget {
  const MapScreen({super.key});

  @override
  State<MapScreen> createState() => _MapScreenState();
}

class _MapScreenState extends State<MapScreen> {
  final FirebaseService _firebaseService = FirebaseService();
  final LocationService _locationService = LocationService();
  static const String _demoUserId = 'demo_user_001';

  GoogleMapController? _mapController;
  final Set<Marker> _markers = {};
  final Set<Circle> _circles = {};
  final Set<Polyline> _polylines = {};

  // 默认位置（北京天安门）
  static const LatLng _defaultPosition = LatLng(39.9042, 116.4074);
  LatLng _currentPosition = _defaultPosition;

  bool _isLoading = true;
  bool _showTrajectory = false;
  StreamSubscription? _locationSubscription;

  @override
  void initState() {
    super.initState();
    _initMap();
  }

  /// 初始化地图数据
  Future<void> _initMap() async {
    // 获取当前位置
    final position = await _locationService.getCurrentPosition();
    if (position != null && mounted) {
      setState(() {
        _currentPosition = LatLng(position.latitude, position.longitude);
      });
    }

    // 监听实时位置更新
    _locationSubscription =
        _firebaseService.streamLatestLocation(_demoUserId).listen((location) {
      if (location != null && mounted) {
        _updateMarkerPosition(
          LatLng(location.latitude, location.longitude),
        );
      }
    });

    // 加载地理围栏并绘制到地图
    _firebaseService.streamGeofences(_demoUserId).listen((geofences) {
      if (mounted) {
        _drawGeofences(geofences);
      }
    });

    if (mounted) {
      setState(() => _isLoading = false);
    }
  }

  /// 更新用户位置标记
  void _updateMarkerPosition(LatLng position) {
    setState(() {
      _currentPosition = position;
      _markers.removeWhere((m) => m.markerId.value == 'user_location');
      _markers.add(
        Marker(
          markerId: const MarkerId('user_location'),
          position: position,
          infoWindow: const InfoWindow(title: '当前位置', snippet: '老人实时位置'),
          icon: BitmapDescriptor.defaultMarkerWithHue(
            BitmapDescriptor.hueGreen,
          ),
        ),
      );
    });

    // 将地图移动到新位置
    _mapController?.animateCamera(CameraUpdate.newLatLng(position));
  }

  /// 绘制地理围栏圆圈
  void _drawGeofences(List<GeofenceData> geofences) {
    setState(() {
      _circles.clear();
      for (final fence in geofences) {
        if (!fence.isActive) continue;
        _circles.add(
          Circle(
            circleId: CircleId(fence.id),
            center: LatLng(fence.centerLatitude, fence.centerLongitude),
            radius: fence.radiusMeters,
            fillColor: Colors.green.withOpacity(0.15),
            strokeColor: Colors.green.withOpacity(0.6),
            strokeWidth: 2,
          ),
        );
        // 围栏中心标记
        _markers.add(
          Marker(
            markerId: MarkerId('fence_${fence.id}'),
            position: LatLng(fence.centerLatitude, fence.centerLongitude),
            infoWindow: InfoWindow(
              title: fence.name,
              snippet: '半径: ${fence.radiusMeters.toInt()}米',
            ),
            icon: BitmapDescriptor.defaultMarkerWithHue(
              BitmapDescriptor.hueOrange,
            ),
          ),
        );
      }
    });
  }

  /// 加载并显示行走轨迹
  Future<void> _loadTrajectory() async {
    try {
      final now = DateTime.now();
      final startOfDay = DateTime(now.year, now.month, now.day);
      final history = await _firebaseService.getLocationHistory(
        _demoUserId,
        startDate: startOfDay,
        endDate: now,
      );

      if (history.isEmpty) {
        if (mounted) {
          ScaffoldMessenger.of(context).showSnackBar(
            const SnackBar(content: Text('今日暂无轨迹数据')),
          );
        }
        return;
      }

      final points =
          history.map((l) => LatLng(l.latitude, l.longitude)).toList();

      setState(() {
        _showTrajectory = true;
        _polylines.clear();
        _polylines.add(
          Polyline(
            polylineId: const PolylineId('trajectory'),
            points: points,
            color: Colors.blue,
            width: 4,
            patterns: [PatternItem.dash(20), PatternItem.gap(10)],
          ),
        );
      });
    } catch (e) {
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(content: Text('加载轨迹失败: $e')),
        );
      }
    }
  }

  @override
  void dispose() {
    _locationSubscription?.cancel();
    _mapController?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('实时定位'),
        actions: [
          // 轨迹切换按钮
          IconButton(
            onPressed: () {
              if (_showTrajectory) {
                setState(() {
                  _showTrajectory = false;
                  _polylines.clear();
                });
              } else {
                _loadTrajectory();
              }
            },
            icon: Icon(
              _showTrajectory ? Icons.timeline : Icons.timeline_outlined,
            ),
            tooltip: _showTrajectory ? '隐藏轨迹' : '显示今日轨迹',
          ),
          // 回到当前位置
          IconButton(
            onPressed: () {
              _mapController?.animateCamera(
                CameraUpdate.newLatLngZoom(_currentPosition, 16),
              );
            },
            icon: const Icon(Icons.my_location),
            tooltip: '回到当前位置',
          ),
        ],
      ),
      body: _isLoading
          ? const Center(child: CircularProgressIndicator())
          : GoogleMap(
              initialCameraPosition: CameraPosition(
                target: _currentPosition,
                zoom: 15,
              ),
              onMapCreated: (controller) {
                _mapController = controller;
                // 地图创建后立即更新标记
                _updateMarkerPosition(_currentPosition);
              },
              markers: _markers,
              circles: _circles,
              polylines: _polylines,
              myLocationEnabled: true,
              myLocationButtonEnabled: false,
              zoomControlsEnabled: true,
              mapToolbarEnabled: false,
            ),
      // 底部位置信息面板
      bottomSheet: Container(
        width: double.infinity,
        padding: const EdgeInsets.all(16),
        decoration: BoxDecoration(
          color: Theme.of(context).colorScheme.surface,
          borderRadius: const BorderRadius.vertical(top: Radius.circular(20)),
          boxShadow: [
            BoxShadow(
              color: Colors.black.withOpacity(0.1),
              blurRadius: 10,
              offset: const Offset(0, -2),
            ),
          ],
        ),
        child: SafeArea(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Row(
                children: [
                  const Icon(Icons.location_on, color: Colors.green),
                  const SizedBox(width: 8),
                  Text(
                    '纬度: ${_currentPosition.latitude.toStringAsFixed(6)}',
                    style: const TextStyle(fontSize: 13),
                  ),
                  const SizedBox(width: 16),
                  Text(
                    '经度: ${_currentPosition.longitude.toStringAsFixed(6)}',
                    style: const TextStyle(fontSize: 13),
                  ),
                ],
              ),
            ],
          ),
        ),
      ),
    );
  }
}
