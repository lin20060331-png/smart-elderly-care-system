/// 取得照護者手機本身的位置
///
/// 長者的位置是 ESP32 GPS 傳上來的（Firestore `locations`），圍欄判斷也在 Cloud Functions。
/// 這裡只用在地圖上的「我的位置」和用手機位置設定圍欄中心，不會上傳，也不會產生警報。
library;

import 'package:geolocator/geolocator.dart';

class LocationService {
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
