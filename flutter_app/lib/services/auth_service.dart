/// 匿名登入、註冊照護者文件，並用配對碼綁定長者
library;

import 'package:firebase_auth/firebase_auth.dart';
import 'package:flutter/foundation.dart';

import '../config/app_config.dart';
import 'firebase_service.dart';

class AuthService {
  static final AuthService _instance = AuthService._internal();
  factory AuthService() => _instance;
  AuthService._internal();

  final FirebaseAuth _auth = FirebaseAuth.instance;

  /// 目前照護者的 uid（尚未登入時為 null）
  String? get uid => _auth.currentUser?.uid;

  /// 綁定結果：null 表示已綁定 ELDER_ID，否則是失敗原因（顯示在設定頁）
  String? bindError;

  /// 匿名登入、寫入 caregivers/{uid}，還沒綁定 ELDER_ID 的話用配對碼申請。
  /// 回傳 null 表示成功，否則回傳失敗原因。
  Future<String?> signInAndRegister() async {
    try {
      var user = _auth.currentUser;
      if (user == null) {
        final credential = await _auth.signInAnonymously();
        user = credential.user;
      }
      if (user == null) {
        bindError = '登入失敗';
        return bindError;
      }

      final service = FirebaseService();
      await service.upsertCaregiver(user.uid);

      if (await service.isBoundTo(user.uid, AppConfig.ELDER_ID)) {
        bindError = null;
      } else {
        bindError = await service.requestBinding(
          user.uid,
          AppConfig.ELDER_ID,
          AppConfig.ELDER_PAIRING_CODE,
        );
      }
    } catch (e) {
      debugPrint('登入或綁定長者失敗: $e');
      bindError = '登入或綁定失敗：$e';
    }
    return bindError;
  }
}
