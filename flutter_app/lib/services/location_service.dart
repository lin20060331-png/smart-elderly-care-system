/// 本機定位服務 - 僅取得「照護者手機本身」的位置
///
/// 注意：長者位置來自 ESP32 GPS（Firestore `locations`），
/// 地理圍欄越界判斷也由 Cloud Functions 依 ESP32 位置執行。
/// 此服務只用於地圖上的「我的位置」以及以本機位置設定圍欄中心，
/// 不會上傳位置，也不會產生任何警報。
library;

import 'package:geolocator/geolocator.dart';

class LocationService {
  // 單例模式
  static final LocationService _instance = LocationService._internal();
  factory LocationService() => _instance;
  LocationService._internal();

  /// 檢查定位服務是否開啟並視需要請求權限；可使用時回傳 true
  Future<bool> ensurePermission() async {
    try {
      final serviceEnabled = await Geolocator.isLocationServiceEnabled();
      if (!serviceEnabled) return false;

      var permission = await Geolocator.checkPermission();
      if (permission == LocationPermission.denied) {
        permission = await Geolocator.requestPermission();
      }
      return permission == LocationPermission.whileInUse ||
          permission == LocationPermission.always;
    } catch (e) {
      return false;
    }
  }

  /// 取得本機目前位置（單次）；無權限或失敗時回傳 null
  Future<Position?> getCurrentPosition() async {
    if (!await ensurePermission()) return null;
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
}
