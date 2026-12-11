/// 定位服务 - GPS 实时追踪与地理围栏越界检测
library;

import 'dart:async';
import 'dart:math';
import 'package:geolocator/geolocator.dart';
import 'package:uuid/uuid.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../services/notification_service.dart';

class LocationService {
  // 单例模式
  static final LocationService _instance = LocationService._internal();
  factory LocationService() => _instance;
  LocationService._internal();

  final FirebaseService _firebaseService = FirebaseService();
  final NotificationService _notificationService = NotificationService();
  final Uuid _uuid = const Uuid();

  StreamSubscription<Position>? _positionSubscription;
  Position? _lastPosition;
  List<GeofenceData> _activeGeofences = [];
  String? _currentUserId;

  /// 初始化定位服务，检查权限并开始追踪
  Future<bool> initialize(String userId) async {
    _currentUserId = userId;

    // 检查定位服务是否开启
    final serviceEnabled = await Geolocator.isLocationServiceEnabled();
    if (!serviceEnabled) {
      return false;
    }

    // 检查并请求定位权限
    var permission = await Geolocator.checkPermission();
    if (permission == LocationPermission.denied) {
      permission = await Geolocator.requestPermission();
      if (permission == LocationPermission.denied) {
        return false;
      }
    }

    if (permission == LocationPermission.deniedForever) {
      return false;
    }

    // 加载活跃的地理围栏列表
    _loadGeofences(userId);

    return true;
  }

  /// 加载用户的地理围栏配置
  void _loadGeofences(String userId) {
    _firebaseService.streamGeofences(userId).listen((geofences) {
      // 仅保留已激活的围栏
      _activeGeofences = geofences.where((g) => g.isActive).toList();
    });
  }

  /// 开始持续定位追踪
  void startTracking() {
    if (_currentUserId == null) return;

    // 定位参数配置：高精度、30 秒间隔、最小移动 10 米
    const locationSettings = LocationSettings(
      accuracy: LocationAccuracy.high,
      distanceFilter: AppConfig.LOCATION_ACCURACY,
    );

    _positionSubscription =
        Geolocator.getPositionStream(locationSettings: locationSettings)
            .listen(
      (Position position) {
        _lastPosition = position;
        _onNewPosition(position);
      },
      onError: (error) {
        // 定位出错时静默处理，避免崩溃
      },
    );
  }

  /// 处理新的位置更新
  void _onNewPosition(Position position) {
    if (_currentUserId == null) return;

    // 保存位置到 Firebase
    final locationData = LocationData(
      id: _uuid.v4(),
      userId: _currentUserId!,
      latitude: position.latitude,
      longitude: position.longitude,
      accuracy: position.accuracy,
      speed: position.speed,
    );
    _firebaseService.saveLocation(locationData);

    // 检查是否越出地理围栏
    _checkGeofenceBreach(position);
  }

  /// 检测是否越出安全围栏区域
  void _checkGeofenceBreach(Position position) {
    for (final fence in _activeGeofences) {
      final distance = _calculateDistance(
        position.latitude,
        position.longitude,
        fence.centerLatitude,
        fence.centerLongitude,
      );

      // 当前位置距围栏中心超过围栏半径，触发越界警报
      if (distance > fence.radiusMeters) {
        _triggerGeofenceAlert(fence, position);
      }
    }
  }

  /// 计算两点间距离（Haversine 公式，返回米）
  double _calculateDistance(
    double lat1,
    double lon1,
    double lat2,
    double lon2,
  ) {
    const double earthRadius = 6371000; // 地球半径（米）
    final dLat = _toRadians(lat2 - lat1);
    final dLon = _toRadians(lon2 - lon1);
    final a = sin(dLat / 2) * sin(dLat / 2) +
        cos(_toRadians(lat1)) *
            cos(_toRadians(lat2)) *
            sin(dLon / 2) *
            sin(dLon / 2);
    final c = 2 * atan2(sqrt(a), sqrt(1 - a));
    return earthRadius * c;
  }

  double _toRadians(double degrees) => degrees * pi / 180;

  /// 触发围栏越界警报
  void _triggerGeofenceAlert(GeofenceData fence, Position position) {
    if (_currentUserId == null) return;

    // 创建警报记录
    final alert = AlertRecord(
      id: _uuid.v4(),
      userId: _currentUserId!,
      type: AlertType.geofenceExit,
      severity: AlertSeverity.high,
      title: '围栏越界警报',
      message: '${fence.name} - 老人已离开安全区域，请及时关注！',
      latitude: position.latitude,
      longitude: position.longitude,
    );

    _firebaseService.createAlert(alert);

    // 发送本地紧急通知
    _notificationService.showAlertNotification(
      title: '围栏越界警报',
      body: '老人已离开安全区域「${fence.name}」，请立即查看！',
      payload: 'geofence_breach',
    );
  }

  /// 获取当前位置（单次）
  Future<Position?> getCurrentPosition() async {
    try {
      return await Geolocator.getCurrentPosition(
        locationSettings: const LocationSettings(
          accuracy: LocationAccuracy.high,
        ),
      );
    } catch (e) {
      return null;
    }
  }

  /// 获取上一次已知位置
  Position? get lastPosition => _lastPosition;

  /// 停止定位追踪
  void stopTracking() {
    _positionSubscription?.cancel();
    _positionSubscription = null;
  }

  /// 释放资源
  void dispose() {
    stopTracking();
    _currentUserId = null;
    _activeGeofences.clear();
  }
}
