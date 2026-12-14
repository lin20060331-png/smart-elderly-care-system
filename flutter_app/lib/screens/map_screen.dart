/// 地圖頁面 - 顯示長者最新位置（ESP32 GPS）、安全圍欄與今日軌跡
library;

import 'dart:async';
import 'package:flutter/material.dart';
import 'package:google_maps_flutter/google_maps_flutter.dart';
import 'package:intl/intl.dart';
import '../config/app_config.dart';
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

  GoogleMapController? _mapController;
  final Set<Marker> _fenceMarkers = {};
  Marker? _elderMarker;
  final Set<Circle> _circles = {};
  final Set<Polyline> _polylines = {};

  // 尚無長者位置時的預設地圖中心（台北市）
  static const LatLng _defaultPosition = LatLng(25.0330, 121.5654);

  /// 長者最新位置（來自 Firestore `locations`）
  LocationData? _elderLocation;

  bool _showTrajectory = false;
  bool _myLocationEnabled = false;
  StreamSubscription<LocationData?>? _locationSubscription;
  StreamSubscription<List<GeofenceData>>? _geofenceSubscription;

  @override
  void initState() {
    super.initState();
    _initMap();
  }

  /// 初始化地圖資料
  void _initMap() {
    // 監聽長者最新位置
    _locationSubscription = _firebaseService
        .streamLatestLocation(AppConfig.ELDER_ID)
        .listen((location) {
      if (location != null && mounted) {
        _updateElderMarker(location);
      }
    }, onError: (e) => debugPrint('位置監聽失敗: $e'));

    // 載入地理圍欄並繪製到地圖
    _geofenceSubscription = _firebaseService
        .streamGeofences(AppConfig.ELDER_ID)
        .listen((geofences) {
      if (mounted) _drawGeofences(geofences);
    }, onError: (e) => debugPrint('圍欄監聽失敗: $e'));

    // 若已取得本機定位權限，才在地圖顯示「我的位置」藍點
    LocationService().ensurePermission().then((granted) {
      if (mounted && granted) setState(() => _myLocationEnabled = true);
    });
  }

  LatLng get _elderLatLng => _elderLocation != null
      ? LatLng(_elderLocation!.latitude, _elderLocation!.longitude)
      : _defaultPosition;

  /// 更新長者位置標記並移動鏡頭
  void _updateElderMarker(LocationData location) {
    final isFirst = _elderLocation == null;
    final position = LatLng(location.latitude, location.longitude);
    setState(() {
      _elderLocation = location;
      _elderMarker = Marker(
        markerId: const MarkerId('elder_location'),
        position: position,
        infoWindow: InfoWindow(
          title: '長者位置',
          snippet: '更新時間 ${DateFormat('MM/dd HH:mm').format(location.timestamp)}',
        ),
        icon: BitmapDescriptor.defaultMarkerWithHue(BitmapDescriptor.hueGreen),
      );
    });

    _mapController?.animateCamera(
      isFirst
          ? CameraUpdate.newLatLngZoom(position, 16)
          : CameraUpdate.newLatLng(position),
    );
  }

  /// 繪製地理圍欄
  void _drawGeofences(List<GeofenceData> geofences) {
    setState(() {
      _circles.clear();
      _fenceMarkers.clear();
      for (final fence in geofences) {
        if (!fence.isActive) continue;
        final center = LatLng(fence.centerLatitude, fence.centerLongitude);
        _circles.add(
          Circle(
            circleId: CircleId(fence.id),
            center: center,
            radius: fence.radiusMeters,
            fillColor: Colors.green.withOpacity(0.15),
            strokeColor: Colors.green.withOpacity(0.6),
            strokeWidth: 2,
          ),
        );
        // 圍欄中心標記
        _fenceMarkers.add(
          Marker(
            markerId: MarkerId('fence_${fence.id}'),
            position: center,
            infoWindow: InfoWindow(
              title: fence.name,
              snippet: '半徑：${fence.radiusMeters.toInt()} 公尺',
            ),
            icon: BitmapDescriptor.defaultMarkerWithHue(
              BitmapDescriptor.hueOrange,
            ),
          ),
        );
      }
    });
  }

  /// 載入並顯示今日移動軌跡
  Future<void> _loadTrajectory() async {
    try {
      final now = DateTime.now();
      final startOfDay = DateTime(now.year, now.month, now.day);
      final history = await _firebaseService.getLocationHistory(
        AppConfig.ELDER_ID,
        startDate: startOfDay,
        endDate: now,
      );

      if (history.isEmpty) {
        if (mounted) {
          ScaffoldMessenger.of(context).showSnackBar(
            const SnackBar(content: Text('今日尚無軌跡資料')),
          );
        }
        return;
      }

      final points =
          history.map((l) => LatLng(l.latitude, l.longitude)).toList();

      if (!mounted) return;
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
          SnackBar(content: Text('載入軌跡失敗：$e')),
        );
      }
    }
  }

  @override
  void dispose() {
    _locationSubscription?.cancel();
    _geofenceSubscription?.cancel();
    _mapController?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final markers = <Marker>{
      ..._fenceMarkers,
      if (_elderMarker != null) _elderMarker!,
    };

    return Scaffold(
      appBar: AppBar(
        title: const Text('即時定位'),
        actions: [
          // 軌跡切換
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
            tooltip: _showTrajectory ? '隱藏軌跡' : '顯示今日軌跡',
          ),
          // 回到長者位置
          IconButton(
            onPressed: () {
              _mapController?.animateCamera(
                CameraUpdate.newLatLngZoom(_elderLatLng, 16),
              );
            },
            icon: const Icon(Icons.person_pin_circle),
            tooltip: '回到長者位置',
          ),
        ],
      ),
      body: GoogleMap(
        initialCameraPosition: CameraPosition(
          target: _elderLatLng,
          zoom: _elderLocation != null ? 16 : 12,
        ),
        onMapCreated: (controller) {
          _mapController = controller;
          if (_elderLocation != null) {
            controller.moveCamera(CameraUpdate.newLatLngZoom(_elderLatLng, 16));
          }
        },
        markers: markers,
        circles: _circles,
        polylines: _polylines,
        myLocationEnabled: _myLocationEnabled,
        myLocationButtonEnabled: _myLocationEnabled,
        zoomControlsEnabled: true,
        mapToolbarEnabled: false,
        padding: const EdgeInsets.only(bottom: 90),
      ),
      // 底部位置資訊面板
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
          child: _elderLocation == null
              ? const Row(
                  children: [
                    Icon(Icons.location_off, color: Colors.grey),
                    SizedBox(width: 8),
                    Expanded(child: Text('尚未收到長者的 GPS 位置資料')),
                  ],
                )
              : Column(
                  mainAxisSize: MainAxisSize.min,
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Row(
                      children: [
                        const Icon(Icons.location_on, color: Colors.green),
                        const SizedBox(width: 8),
                        Expanded(
                          child: Text(
                            '緯度 ${_elderLocation!.latitude.toStringAsFixed(6)}，'
                            '經度 ${_elderLocation!.longitude.toStringAsFixed(6)}',
                            style: const TextStyle(fontSize: 13),
                          ),
                        ),
                      ],
                    ),
                    const SizedBox(height: 4),
                    Text(
                      '更新時間：${DateFormat('yyyy/MM/dd HH:mm:ss').format(_elderLocation!.timestamp)}'
                      '${_elderLocation!.speed != null ? '　速度：${_elderLocation!.speed!.toStringAsFixed(1)} km/h' : ''}',
                      style: TextStyle(fontSize: 12, color: Colors.grey[600]),
                    ),
                  ],
                ),
        ),
      ),
    );
  }
}
