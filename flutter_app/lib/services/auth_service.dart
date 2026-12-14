/// 驗證服務 - Firebase 匿名登入並註冊照護者文件
library;

import 'package:firebase_auth/firebase_auth.dart';
import 'package:flutter/foundation.dart';

import 'firebase_service.dart';

class AuthService {
  // 單例模式
  static final AuthService _instance = AuthService._internal();
  factory AuthService() => _instance;
  AuthService._internal();

  final FirebaseAuth _auth = FirebaseAuth.instance;

  /// 目前照護者的 uid（尚未登入時為 null）
  String? get uid => _auth.currentUser?.uid;

  /// 確保已登入：若尚未登入則以匿名方式登入，
  /// 並寫入 caregivers/{uid} = { elderIds: [ELDER_ID], updatedAt }。
  /// 回傳 uid；失敗時回傳 null（例如 Firebase 主控台未啟用匿名登入）。
  Future<String?> signInAndRegister() async {
    try {
      var user = _auth.currentUser;
      if (user == null) {
        final credential = await _auth.signInAnonymously();
        user = credential.user;
      }
      if (user == null) return null;

      await FirebaseService().upsertCaregiver(user.uid);
      return user.uid;
    } catch (e) {
      debugPrint('匿名登入或註冊照護者失敗: $e');
      return null;
    }
  }
}
