/**
 * 智慧長者照護系統 - Firebase Cloud Functions
 *
 * 功能：
 *   1. 地理圍欄越界偵測與通知
 *   2. 跌倒警報處理
 *   3. 健康異常偵測（心率/血氧）
 *   4. 定時用藥提醒
 */

const functions = require("firebase-functions");
const admin = require("firebase-admin");

admin.initializeApp();

const db = admin.database();
const firestore = admin.firestore();
const messaging = admin.messaging();

// ===== 常數設定 =====

// 健康指標正常範圍
const HEALTH_THRESHOLDS = {
  heartRate: { min: 50, max: 120, label: "心率" },
  oxygen: { min: 90, max: 100, label: "血氧" },
};

// 警報嚴重等級
const SEVERITY = {
  LOW: "low",
  MEDIUM: "medium",
  HIGH: "high",
};

// ===== 輔助函數 =====

/**
 * 計算兩個 GPS 座標之間的距離（Haversine 公式）
 * @param {number} lat1 - 緯度1
 * @param {number} lon1 - 經度1
 * @param {number} lat2 - 緯度2
 * @param {number} lon2 - 經度2
 * @returns {number} 距離（公尺）
 */
function haversineDistance(lat1, lon1, lat2, lon2) {
  const R = 6371000; // 地球半徑（公尺）
  const toRad = (deg) => (deg * Math.PI) / 180;
  const dLat = toRad(lat2 - lat1);
  const dLon = toRad(lon2 - lon1);
  const a =
    Math.sin(dLat / 2) ** 2 +
    Math.cos(toRad(lat1)) * Math.cos(toRad(lat2)) * Math.sin(dLon / 2) ** 2;
  const c = 2 * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
  return R * c;
}

/**
 * 發送 FCM 推播通知給照護者
 * @param {string} userId - 被照護者 ID
 * @param {string} title - 通知標題
 * @param {string} body - 通知內容
 * @param {object} extraData - 額外資料
 */
async function notifyCaregivers(userId, title, body, extraData = {}) {
  // 查詢所有負責此用戶的照護者
  const caregiversSnap = await db.ref("caregivers").once("value");
  const caregivers = caregiversSnap.val() || {};

  const tokens = [];
  for (const [cgId, cgData] of Object.entries(caregivers)) {
    if (cgData.patients && cgData.patients[userId] === true) {
      if (cgData.profile && cgData.profile.fcmToken) {
        tokens.push(cgData.profile.fcmToken);
      }
    }
  }

  if (tokens.length === 0) {
    console.log(`用戶 ${userId} 沒有對應的照護者 FCM token`);
    return;
  }

  // 構建推播訊息
  const message = {
    notification: { title, body },
    data: {
      userId,
      timestamp: new Date().toISOString(),
      ...Object.fromEntries(
        Object.entries(extraData).map(([k, v]) => [k, String(v)])
      ),
    },
    tokens,
  };

  try {
    const response = await messaging.sendEachForMulticast(message);
    console.log(`成功發送 ${response.successCount} 則通知，失敗 ${response.failureCount} 則`);
  } catch (error) {
    console.error("推播通知發送失敗：", error);
  }
}

/**
 * 寫入警報紀錄到 Realtime Database 和 Firestore
 */
async function createAlert(userId, alertType, message, severity, details = {}) {
  const timestamp = new Date().toISOString().replace("T", " ").substring(0, 19);
  const alertData = {
    type: alertType,
    userId,
    timestamp,
    message,
    severity,
    acknowledged: false,
    details,
  };

  // 同時寫入 Realtime DB 和 Firestore
  const alertId = `alert_${Date.now()}`;
  await Promise.all([
    db.ref(`alerts/${userId}/${alertId}`).set(alertData),
    firestore.collection("alerts").doc(alertId).set(alertData),
  ]);

  return alertId;
}

// ===== 1. 地理圍欄越界偵測 =====

/**
 * 地理圍欄越界偵測
 * 當用戶位置更新時觸發，檢查是否超出安全區域
 */
exports.onLocationUpdate = functions.database
  .ref("/users/{userId}/location")
  .onWrite(async (change, context) => {
    const userId = context.params.userId;
    const locationData = change.after.val();

    if (!locationData || !locationData.latitude || !locationData.longitude) {
      return null;
    }

    // 讀取該用戶的地理圍欄設定
    const geofenceSnap = await db.ref(`users/${userId}/geofence`).once("value");
    const geofence = geofenceSnap.val();

    if (!geofence || !geofence.enabled) {
      console.log(`用戶 ${userId} 未設定地理圍欄或已停用`);
      return null;
    }

    // 計算目前位置與圍欄中心的距離
    const distance = haversineDistance(
      locationData.latitude,
      locationData.longitude,
      geofence.centerLat,
      geofence.centerLng
    );

    console.log(`用戶 ${userId} 距離圍欄中心 ${distance.toFixed(1)} 公尺（上限 ${geofence.radiusMeters} 公尺）`);

    // 判斷是否超出圍欄範圍
    if (distance > geofence.radiusMeters) {
      const label = geofence.label || "安全區域";
      const severity = distance > geofence.radiusMeters * 2 ? SEVERITY.HIGH : SEVERITY.MEDIUM;
      const alertMsg = `用戶已離開${label}（距離中心 ${distance.toFixed(0)} 公尺，上限 ${geofence.radiusMeters} 公尺）`;

      // 建立警報紀錄
      await createAlert(userId, "geofence_violation", alertMsg, severity, {
        latitude: locationData.latitude,
        longitude: locationData.longitude,
        distance: Math.round(distance),
        radiusMeters: geofence.radiusMeters,
      });

      // 發送推播通知給照護者
      await notifyCaregivers(userId, "⚠️ 地理圍欄警報", alertMsg, {
        alertType: "geofence_violation",
        latitude: String(locationData.latitude),
        longitude: String(locationData.longitude),
      });
    }

    return null;
  });

// ===== 2. 跌倒警報處理 =====

/**
 * 跌倒警報處理
 * 當裝置偵測到跌倒並寫入 fallEvents 時觸發
 * 自動通知照護者並記錄警報
 */
exports.onFallDetected = functions.database
  .ref("/users/{userId}/fallEvents/{eventId}")
  .onCreate(async (snapshot, context) => {
    const userId = context.params.userId;
    const eventId = context.params.eventId;
    const fallData = snapshot.val();

    console.log(`偵測到用戶 ${userId} 跌倒事件：${eventId}`);

    // 根據加速度峰值判斷嚴重程度
    let severity = fallData.severity || SEVERITY.MEDIUM;
    if (fallData.accelerationPeak && fallData.accelerationPeak > 5.0) {
      severity = SEVERITY.HIGH;
    }

    const alertMsg = `偵測到跌倒事件！位置：${fallData.latitude.toFixed(4)}, ${fallData.longitude.toFixed(4)}，嚴重程度：${severity}`;

    // 建立警報
    await createAlert(userId, "fall", alertMsg, severity, {
      eventId,
      latitude: fallData.latitude,
      longitude: fallData.longitude,
      accelerationPeak: fallData.accelerationPeak || null,
    });

    // 讀取用戶個人資料以取得姓名
    const profileSnap = await db.ref(`users/${userId}/profile`).once("value");
    const profile = profileSnap.val() || {};
    const userName = profile.name || userId;

    // 通知所有照護者
    await notifyCaregivers(
      userId,
      "🚨 跌倒警報",
      `${userName} 可能發生跌倒！位置：${fallData.latitude.toFixed(4)}, ${fallData.longitude.toFixed(4)}`,
      {
        alertType: "fall",
        severity,
        eventId,
        latitude: String(fallData.latitude),
        longitude: String(fallData.longitude),
      }
    );

    // 若嚴重程度為 HIGH，同時發送通知給用戶的緊急聯絡人
    if (severity === SEVERITY.HIGH && profile.emergencyContact) {
      console.log(`高嚴重度跌倒，準備通知緊急聯絡人：${profile.emergencyContact}`);
      // 此處可整合簡訊服務（如 Twilio）發送緊急簡訊
      // await sendEmergencySMS(profile.emergencyContact, alertMsg);
    }

    // 標記事件已發送通知
    await snapshot.ref.update({ notificationSent: true });

    return null;
  });

// ===== 3. 健康異常偵測 =====

/**
 * 健康異常偵測
 * 當新的健康數據寫入時觸發，檢查心率和血氧是否在正常範圍內
 */
exports.onHealthDataUpdate = functions.database
  .ref("/users/{userId}/healthData/{recordId}")
  .onCreate(async (snapshot, context) => {
    const userId = context.params.userId;
    const recordId = context.params.recordId;
    const healthData = snapshot.val();

    console.log(`收到用戶 ${userId} 健康數據：HR=${healthData.heartRate}, SpO2=${healthData.oxygen}`);

    const anomalies = [];

    // 檢查各項健康指標是否超出正常範圍
    for (const [metric, threshold] of Object.entries(HEALTH_THRESHOLDS)) {
      const value = healthData[metric];
      if (value === undefined || value === null) continue;

      if (value < threshold.min || value > threshold.max) {
        const direction = value < threshold.min ? "過低" : "過高";
        anomalies.push({
          metric,
          label: threshold.label,
          value,
          direction,
          normalRange: { min: threshold.min, max: threshold.max },
        });
      }
    }

    // 如果沒有異常則不做任何處理
    if (anomalies.length === 0) {
      console.log(`用戶 ${userId} 健康數據正常`);
      return null;
    }

    // 組合異常訊息
    const anomalyMessages = anomalies.map(
      (a) => `${a.label}${a.direction}：${a.value}（正常範圍：${a.normalRange.min}-${a.normalRange.max}）`
    );
    const alertMsg = `健康異常警報：${anomalyMessages.join("；")}`;

    // 依據異常數量和嚴重程度判斷等級
    let severity = SEVERITY.MEDIUM;
    const hasLowOxygen = anomalies.some((a) => a.metric === "oxygen" && a.value < 85);
    const hasExtremeHR = anomalies.some(
      (a) => a.metric === "heartRate" && (a.value > 150 || a.value < 40)
    );
    if (hasLowOxygen || hasExtremeHR || anomalies.length >= 2) {
      severity = SEVERITY.HIGH;
    }

    // 建立警報
    await createAlert(userId, "health_anomaly", alertMsg, severity, {
      recordId,
      anomalies,
    });

    // 通知照護者
    const profileSnap = await db.ref(`users/${userId}/profile`).once("value");
    const userName = (profileSnap.val() || {}).name || userId;

    await notifyCaregivers(
      userId,
      `⚠️ ${userName} 健康異常`,
      alertMsg,
      { alertType: "health_anomaly", severity }
    );

    return null;
  });

// ===== 4. 定時用藥提醒 =====

/**
 * 定時用藥提醒
 * 每分鐘執行一次，檢查是否有需要提醒的用藥排程
 * 使用 Cloud Scheduler，每分鐘觸發一次
 */
exports.scheduledMedicationReminder = functions.pubsub
  .schedule("every 1 minutes")
  .timeZone("Asia/Taipei")
  .onRun(async (context) => {
    // 取得目前時間（HH:mm 格式，用於比對用藥時間）
    const now = new Date();
    const currentTime = now.toLocaleTimeString("zh-TW", {
      hour: "2-digit",
      minute: "2-digit",
      hour12: false,
      timeZone: "Asia/Taipei",
    });

    console.log(`檢查用藥提醒，目前時間：${currentTime}`);

    // 讀取所有用戶
    const usersSnap = await db.ref("users").once("value");
    const users = usersSnap.val() || {};

    for (const [userId, userData] of Object.entries(users)) {
      if (!userData.medications) continue;

      const dueMedications = [];

      // 檢查每個用藥設定
      for (const [medId, med] of Object.entries(userData.medications)) {
        if (!med.active) continue;

        // 用藥時間可能有多個，以逗號分隔（如 "08:00,18:00"）
        const schedules = med.schedule.split(",").map((s) => s.trim());

        if (schedules.includes(currentTime)) {
          dueMedications.push(med);
        }
      }

      if (dueMedications.length === 0) continue;

      // 組合提醒訊息
      const medList = dueMedications
        .map((m) => `${m.name} ${m.dosage}`)
        .join("、");
      const reminderMsg = `請記得服用：${medList}`;

      console.log(`用戶 ${userId} 用藥提醒：${reminderMsg}`);

      // 寫入通知紀錄
      const notifId = `notif_med_${Date.now()}`;
      const timestamp = now.toISOString().replace("T", " ").substring(0, 19);

      await db.ref(`notifications/${userId}/${notifId}`).set({
        type: "medication_reminder",
        targetUserId: userId,
        timestamp,
        title: "💊 用藥提醒",
        body: reminderMsg,
        read: false,
        medications: dueMedications.map((m) => m.name),
      });

      // 發送推播通知給用戶裝置和照護者
      if (userData.profile && userData.profile.fcmToken) {
        try {
          await messaging.send({
            notification: { title: "💊 用藥提醒", body: reminderMsg },
            token: userData.profile.fcmToken,
          });
        } catch (err) {
          console.error(`發送用藥提醒給用戶 ${userId} 失敗：`, err);
        }
      }

      // 同時通知照護者
      await notifyCaregivers(userId, "💊 用藥提醒", `${(userData.profile || {}).name || userId}：${reminderMsg}`);
    }

    return null;
  });

/**
 * HTTP 端點：手動觸發健康狀態檢查（供管理後台使用）
 */
exports.manualHealthCheck = functions.https.onCall(async (data, context) => {
  // 驗證呼叫者身份
  if (!context.auth) {
    throw new functions.https.HttpsError("unauthenticated", "必須登入才能執行此操作");
  }

  const userId = data.userId;
  if (!userId) {
    throw new functions.https.HttpsError("invalid-argument", "必須提供 userId");
  }

  // 讀取最新健康數據
  const healthSnap = await db
    .ref(`users/${userId}/healthData`)
    .orderByChild("timestamp")
    .limitToLast(1)
    .once("value");

  const records = healthSnap.val();
  if (!records) {
    return { status: "no_data", message: "找不到健康數據" };
  }

  const latestRecord = Object.values(records)[0];
  const anomalies = [];

  for (const [metric, threshold] of Object.entries(HEALTH_THRESHOLDS)) {
    const value = latestRecord[metric];
    if (value !== undefined && (value < threshold.min || value > threshold.max)) {
      anomalies.push({ metric, label: threshold.label, value });
    }
  }

  return {
    status: anomalies.length > 0 ? "anomaly_detected" : "normal",
    latestRecord,
    anomalies,
    checkedAt: new Date().toISOString(),
  };
});
