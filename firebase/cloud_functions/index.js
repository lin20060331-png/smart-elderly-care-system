/**
 * 智慧長者照護系統 Cloud Functions
 *
 * ESP32 把資料寫進 Realtime Database，這邊負責轉存到 App 讀的 Firestore、
 * 判斷要不要發警報，再用 FCM 推播給照護者。
 *   onHealthDataCreate     /users/{elderId}/healthData/{pushId}  心率、血氧
 *   onLocationWrite        /users/{elderId}/location             位置、電子圍欄
 *   onFallEventCreate      /users/{elderId}/fallEvents/{pushId}  跌倒（App 推播＋LINE）
 *   onSosEventCreate       /users/{elderId}/sosEvents/{pushId}   緊急按鈕（App 推播＋LINE）
 *   scheduledReminderCheck 每 5 分鐘檢查 reminders
 *   manualHealthCheck      App 手動查詢最新狀態
 *   onGeofenceWrite        geofences 變動時同步到 RTDB，給 ESP32 下載
 *   onBindRequestCreate    驗證配對碼後把長者加入照護者的 elderIds
 *
 * firebase-functions v6 根模組預設是 v2 API，這裡用 v1 寫法，
 * 所以要從 "firebase-functions/v1" 匯入。
 */

const functions = require("firebase-functions/v1");
const admin = require("firebase-admin");

admin.initializeApp();

const rtdb = admin.database();
const firestore = admin.firestore();
const messaging = admin.messaging();
const { Timestamp, FieldValue } = admin.firestore;

// 門檻值要跟 ESP32 config.h、App app_config.dart 一致
// 心率正常範圍 50–120 bpm
const HEART_RATE_MIN = 50;
const HEART_RATE_MAX = 120;
// 血氧低於 90% 即警報
const SPO2_MIN = 90;
// 同一長者、同一類型警報最短間隔（5 分鐘）
const ALERT_THROTTLE_MS = 5 * 60 * 1000;

// 警報類型（必須與 App 的 AlertType enum 名稱完全一致）
const ALERT_TYPE = {
  FALL: "fall",
  SOS: "sos",
  GEOFENCE_EXIT: "geofenceExit",
  ABNORMAL_HEART_RATE: "abnormalHeartRate",
  LOW_SPO2: "lowSpO2",
};

// 警報嚴重等級（必須與 App 的 AlertSeverity enum 名稱完全一致）
const SEVERITY = {
  LOW: "low",
  MEDIUM: "medium",
  HIGH: "high",
  CRITICAL: "critical",
};

// Firestore 集合名稱
const COL = {
  HEALTH: "health_records",
  LOCATIONS: "locations",
  ALERTS: "alerts",
  GEOFENCES: "geofences",
  REMINDERS: "reminders",
  CAREGIVERS: "caregivers",
  BIND_REQUESTS: "bindRequests",
};

// 提醒排程檢查間隔與回溯視窗
const REMINDER_CHECK_MINUTES = 5;
const REMINDER_LOOKBACK_MS = 10 * 60 * 1000;
// 台灣時區固定 UTC+8（無日光節約時間）
const TAIPEI_OFFSET_MS = 8 * 60 * 60 * 1000;

/**
 * 取得事件時間（epoch 毫秒）。
 * 若裝置有提供合理的 timestamp（2020 年後且不超過目前時間 1 天）則使用之，
 * 否則（例如 NTP 尚未同步而省略欄位）改用伺服器目前時間。
 * @param {object} data - RTDB 資料
 * @returns {number} epoch 毫秒
 */
function resolveTimestampMs(data) {
  const now = Date.now();
  const ts = data && data.timestamp;
  const MIN_VALID_MS = Date.UTC(2020, 0, 1);
  if (typeof ts === "number" && Number.isFinite(ts) &&
      ts >= MIN_VALID_MS && ts <= now + 24 * 60 * 60 * 1000) {
    return ts;
  }
  return now;
}

// (0, 0) 視為 GPS 沒定位到
function isValidCoord(lat, lng) {
  return typeof lat === "number" && typeof lng === "number" &&
    Number.isFinite(lat) && Number.isFinite(lng) &&
    lat >= -90 && lat <= 90 && lng >= -180 && lng <= 180 &&
    !(lat === 0 && lng === 0);
}

function toNumber(value, fallback) {
  const n = Number(value);
  return Number.isFinite(n) ? n : fallback;
}

// Haversine 公式，回傳公尺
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
 * 警報節流：同一長者、同一類型 5 分鐘內最多一次。
 * 跌倒（fall）和緊急按鈕（sos）屬緊急事件，不做節流，每次都通知。
 * 使用 RTDB transaction 確保並發觸發時只有一個能通過。
 * 上次警報時間存於 /alertThrottle/{elderId}/{type}（epoch 毫秒）。
 * @returns {Promise<boolean>} true 表示可以發出警報
 */
async function acquireAlertSlot(elderId, type) {
  if (type === ALERT_TYPE.FALL || type === ALERT_TYPE.SOS) return true;
  const ref = rtdb.ref(`alertThrottle/${elderId}/${type}`);
  const now = Date.now();
  const result = await ref.transaction((last) => {
    if (typeof last === "number" && now - last < ALERT_THROTTLE_MS) {
      return; // 回傳 undefined 代表放棄交易（仍在節流期間）
    }
    return now;
  });
  return result.committed;
}

/**
 * 發送 FCM 推播給負責此長者的所有照護者。
 * 照護者來源：Firestore caregivers 集合中 elderIds 包含 elderId 的文件。
 * 失效的 token 會自動從照護者文件中移除。
 */
async function notifyCaregivers(elderId, title, body, extraData = {}) {
  const snap = await firestore
    .collection(COL.CAREGIVERS)
    .where("elderIds", "array-contains", elderId)
    .get();

  const tokens = [];
  const tokenOwners = []; // 與 tokens 對應的照護者文件參照
  snap.forEach((doc) => {
    const token = doc.get("fcmToken");
    if (typeof token === "string" && token.length > 0 && !tokens.includes(token)) {
      tokens.push(token);
      tokenOwners.push(doc.ref);
    }
  });

  if (tokens.length === 0) {
    console.log(`長者 ${elderId} 沒有可用的照護者 FCM token，略過推播`);
    return;
  }

  // FCM data 欄位的值必須全部為字串
  const data = { elderId };
  for (const [k, v] of Object.entries(extraData)) {
    if (v !== undefined && v !== null) data[k] = String(v);
  }

  try {
    const response = await messaging.sendEachForMulticast({
      tokens,
      notification: { title, body },
      data,
      android: { priority: "high" },
      apns: { payload: { aps: { sound: "default" } } },
    });
    console.log(`推播結果：成功 ${response.successCount} 則，失敗 ${response.failureCount} 則`);

    // 移除失效的 token
    const cleanups = [];
    response.responses.forEach((r, i) => {
      if (r.success || !r.error) return;
      const code = r.error.code;
      if (code === "messaging/registration-token-not-registered" ||
          code === "messaging/invalid-registration-token") {
        console.log(`移除失效的 FCM token（照護者 ${tokenOwners[i].id}）`);
        cleanups.push(tokenOwners[i].update({ fcmToken: FieldValue.delete() }));
      } else {
        console.error(`推播失敗（照護者 ${tokenOwners[i].id}）：${code}`);
      }
    });
    await Promise.all(cleanups);
  } catch (error) {
    console.error("推播通知發送失敗：", error);
  }
}

/**
 * 建立警報：節流檢查 → 寫入 Firestore alerts → FCM 推播。
 * alerts 文件欄位與 App 的 AlertRecord 完全一致。
 * @returns {Promise<string|null>} 新警報文件 ID；若被節流則為 null
 */
async function raiseAlert(elderId, { type, severity, title, message, latitude, longitude, createdAtMs }) {
  const allowed = await acquireAlertSlot(elderId, type);
  if (!allowed) {
    console.log(`長者 ${elderId} 的 ${type} 警報在 5 分鐘內已發出過，本次略過`);
    return null;
  }

  const hasCoord = isValidCoord(latitude, longitude);
  const alertDoc = {
    userId: elderId,
    type,
    severity,
    title,
    message,
    latitude: hasCoord ? latitude : null,
    longitude: hasCoord ? longitude : null,
    isRead: false,
    isResolved: false,
    createdAt: Timestamp.fromMillis(createdAtMs || Date.now()),
  };

  const ref = await firestore.collection(COL.ALERTS).add(alertDoc);
  console.log(`已建立警報 ${ref.id}（長者 ${elderId}，類型 ${type}，等級 ${severity}）`);

  await notifyCaregivers(elderId, title, message, {
    alertId: ref.id,
    type,
    severity,
    latitude: alertDoc.latitude,
    longitude: alertDoc.longitude,
  });

  return ref.id;
}

// LINE Messaging API 推播
//
// token 不寫在程式碼裡，而是存在 Firebase 的雲端密鑰（Secret Manager）：
//   firebase functions:secrets:set LINE_CHANNEL_ACCESS_TOKEN
// 有用到 LINE 的函式要在 runWith({ secrets: LINE_SECRETS }) 宣告，部署後才讀得到。
//
// 發給誰：
//   預設「廣播」給所有加官方帳號好友的人（家屬加好友就會收到）。
//   若在 cloud_functions/.env 設定 LINE_TARGET_ID=U...，就只推播給那個人。
const LINE_SECRETS = ["LINE_CHANNEL_ACCESS_TOKEN"];
const LINE_PUSH_URL = "https://api.line.me/v2/bot/message/push";
const LINE_BROADCAST_URL = "https://api.line.me/v2/bot/message/broadcast";

// epoch 毫秒 -> 台灣時間字串，例如 2026-12-18 16:15:46
function formatTaipeiTime(ms) {
  const d = new Date(ms + TAIPEI_OFFSET_MS);
  const p = (n) => String(n).padStart(2, "0");
  return `${d.getUTCFullYear()}-${p(d.getUTCMonth() + 1)}-${p(d.getUTCDate())} ` +
    `${p(d.getUTCHours())}:${p(d.getUTCMinutes())}:${p(d.getUTCSeconds())}`;
}

/**
 * 發一則 LINE 文字訊息（有 LINE_TARGET_ID 就推播給他，否則廣播給所有好友）。
 * 沒設定 token 時只記錄、不報錯，
 * 這樣就算還沒建 LINE 頻道，App 推播也照常運作。
 * 不會丟出例外。
 * @returns {Promise<boolean>} true 表示 LINE 回應成功
 */
async function sendLineMessage(text) {
  const token = (process.env.LINE_CHANNEL_ACCESS_TOKEN || "").trim();
  const to = (process.env.LINE_TARGET_ID || "").trim();
  if (!token) {
    console.log("未設定 LINE token，略過 LINE 推播");
    return false;
  }
  const messages = [{ type: "text", text: text.slice(0, 5000) }];
  const url = to ? LINE_PUSH_URL : LINE_BROADCAST_URL;
  const payload = to ? { to, messages } : { messages };
  try {
    const res = await fetch(url, {
      method: "POST",
      headers: {
        "Content-Type": "application/json",
        "Authorization": `Bearer ${token}`,
      },
      body: JSON.stringify(payload),
    });
    if (!res.ok) {
      // 401：token 錯誤；400：收訊對象錯誤或對方沒加好友；429：超過每月免費則數
      console.error(`LINE 推播失敗：HTTP ${res.status} ${await res.text()}`);
      return false;
    }
    console.log(`LINE ${to ? "推播" : "廣播"}成功`);
    return true;
  } catch (error) {
    console.error("LINE 推播發生錯誤：", error);
    return false;
  }
}

// 1. 健康數據：鏡像 + 門檻警報

exports.onHealthDataCreate = functions.database
  .ref("/users/{elderId}/healthData/{pushId}")
  .onCreate(async (snapshot, context) => {
    const elderId = context.params.elderId;
    const data = snapshot.val() || {};
    const tsMs = resolveTimestampMs(data);

    const heartRate = Math.round(toNumber(data.heartRate, 0));
    const spO2 = toNumber(data.spO2, 0);
    const steps = Math.round(toNumber(data.steps, 0));

    console.log(`收到長者 ${elderId} 健康數據：心率=${heartRate}，血氧=${spO2}，步數=${steps}`);

    // 鏡像寫入 Firestore health_records（欄位與 App 的 HealthData 一致）
    await firestore.collection(COL.HEALTH).add({
      userId: elderId,
      heartRate,
      spO2,
      steps,
      sleepHours: 0,
      temperature: 36.5,
      recordedAt: Timestamp.fromMillis(tsMs),
    });

    const tasks = [];

    // 心率異常（0 代表無讀值，不判斷）
    if (heartRate > 0 && (heartRate < HEART_RATE_MIN || heartRate > HEART_RATE_MAX)) {
      const direction = heartRate < HEART_RATE_MIN ? "過低" : "過高";
      const severity = (heartRate < 40 || heartRate > 150) ? SEVERITY.CRITICAL : SEVERITY.HIGH;
      tasks.push(raiseAlert(elderId, {
        type: ALERT_TYPE.ABNORMAL_HEART_RATE,
        severity,
        title: `心率${direction}警報`,
        message: `心率 ${heartRate} bpm${direction}（正常範圍 ${HEART_RATE_MIN}–${HEART_RATE_MAX} bpm）`,
        latitude: null,
        longitude: null,
        createdAtMs: tsMs,
      }));
    }

    // 血氧過低（0 代表無讀值，不判斷）
    if (spO2 > 0 && spO2 < SPO2_MIN) {
      const severity = spO2 < 85 ? SEVERITY.CRITICAL : SEVERITY.HIGH;
      tasks.push(raiseAlert(elderId, {
        type: ALERT_TYPE.LOW_SPO2,
        severity,
        title: "血氧過低警報",
        message: `血氧 ${spO2}% 低於 ${SPO2_MIN}%`,
        latitude: null,
        longitude: null,
        createdAtMs: tsMs,
      }));
    }

    await Promise.all(tasks);
    return null;
  });

// 2. 位置更新：鏡像 + 地理圍欄越界偵測

exports.onLocationWrite = functions.database
  .ref("/users/{elderId}/location")
  .onWrite(async (change, context) => {
    const elderId = context.params.elderId;
    if (!change.after.exists()) {
      return null; // 節點被刪除，不處理
    }

    const data = change.after.val() || {};
    const latitude = toNumber(data.latitude, NaN);
    const longitude = toNumber(data.longitude, NaN);
    if (!isValidCoord(latitude, longitude)) {
      console.log(`長者 ${elderId} 位置資料無效，略過`);
      return null;
    }
    const tsMs = resolveTimestampMs(data);

    // 鏡像寫入 Firestore locations（欄位與 App 的 LocationData 一致）
    // 裝置未回報精度，若無 accuracy 欄位則寫入 null（App 端為可為空的 double）
    await firestore.collection(COL.LOCATIONS).add({
      userId: elderId,
      latitude,
      longitude,
      accuracy: typeof data.accuracy === "number" ? data.accuracy : null,
      speed: toNumber(data.speed, 0), // km/h
      timestamp: Timestamp.fromMillis(tsMs),
    });

    // 讀取此長者所有啟用中的地理圍欄
    const fencesSnap = await firestore
      .collection(COL.GEOFENCES)
      .where("userId", "==", elderId)
      .where("isActive", "==", true)
      .get();

    if (fencesSnap.empty) {
      return null;
    }

    const stateRef = rtdb.ref(`geofenceState/${elderId}`);
    const prevStateSnap = await stateRef.once("value");
    const prevState = prevStateSnap.val() || {};
    const newState = {};
    const exited = [];

    fencesSnap.forEach((doc) => {
      const fence = doc.data();
      const cLat = toNumber(fence.centerLatitude, NaN);
      const cLng = toNumber(fence.centerLongitude, NaN);
      const radius = toNumber(fence.radiusMeters, 0);
      if (!isValidCoord(cLat, cLng) || radius <= 0) return;

      const distance = haversineDistance(latitude, longitude, cLat, cLng);
      const inside = distance <= radius;
      newState[doc.id] = inside;

      // 僅在「先前在圍欄內 → 現在在圍欄外」時觸發；
      // 首次無狀態時只記錄狀態、不發警報
      if (prevState[doc.id] === true && !inside) {
        exited.push({ name: fence.name || "安全區域", distance, radius });
      }
    });

    // 更新圍欄內外狀態（僅保留目前啟用的圍欄）
    await stateRef.set(Object.keys(newState).length > 0 ? newState : null);

    if (exited.length > 0) {
      const names = exited.map((f) => f.name).join("、");
      const detail = exited
        .map((f) => `${f.name}：距中心 ${Math.round(f.distance)} 公尺（半徑 ${Math.round(f.radius)} 公尺）`)
        .join("；");
      await raiseAlert(elderId, {
        type: ALERT_TYPE.GEOFENCE_EXIT,
        severity: SEVERITY.HIGH,
        title: "地理圍欄警報",
        message: `長者已離開${names}。${detail}`,
        latitude,
        longitude,
        createdAtMs: tsMs,
      });
    }

    return null;
  });

// 3. 跌倒事件

exports.onFallEventCreate = functions
  .runWith({ secrets: LINE_SECRETS })
  .database.ref("/users/{elderId}/fallEvents/{pushId}")
  .onCreate(async (snapshot, context) => {
    const elderId = context.params.elderId;
    const data = snapshot.val() || {};
    const tsMs = resolveTimestampMs(data);

    const lat = toNumber(data.latitude, NaN);
    const lng = toNumber(data.longitude, NaN);
    const hasCoord = data.gpsValid !== false && isValidCoord(lat, lng);
    const confidence = toNumber(data.confidence, NaN);

    console.log(`偵測到長者 ${elderId} 跌倒事件：${context.params.pushId}`);

    let message = "偵測到疑似跌倒，請立即確認長者狀況！";
    if (hasCoord) {
      message += `位置：${lat.toFixed(5)}, ${lng.toFixed(5)}`;
    } else {
      message += "（目前無 GPS 定位）";
    }
    if (Number.isFinite(confidence)) {
      message += `，信心度 ${Math.round(confidence * (confidence <= 1 ? 100 : 1))}%`;
    }

    // LINE 和 App 警報同時進行，Firestore 出錯也不會擋住 LINE
    const linePromise = sendLineMessage(
      `⚠️【跌倒警報】長者 ${elderId}\n${message}\n時間：${formatTaipeiTime(tsMs)}`);

    try {
      await raiseAlert(elderId, {
        type: ALERT_TYPE.FALL,
        severity: SEVERITY.CRITICAL,
        title: "跌倒警報",
        message,
        latitude: hasCoord ? lat : null,
        longitude: hasCoord ? lng : null,
        createdAtMs: tsMs,
      });
    } finally {
      await linePromise;
    }

    return null;
  });

// 3-1. 緊急按鈕（長者自己按下 SOS）

exports.onSosEventCreate = functions
  .runWith({ secrets: LINE_SECRETS })
  .database.ref("/users/{elderId}/sosEvents/{pushId}")
  .onCreate(async (snapshot, context) => {
    const elderId = context.params.elderId;
    const data = snapshot.val() || {};
    const tsMs = resolveTimestampMs(data);

    const lat = toNumber(data.latitude, NaN);
    const lng = toNumber(data.longitude, NaN);
    const hasCoord = data.gpsValid !== false && isValidCoord(lat, lng);

    console.log(`長者 ${elderId} 按下緊急按鈕：${context.params.pushId}`);

    let message = "長者按下緊急求救按鈕，請立即聯絡或前往確認！";
    message += hasCoord ? `位置：${lat.toFixed(5)}, ${lng.toFixed(5)}` : "（目前無 GPS 定位）";

    const linePromise = sendLineMessage(
      `🆘【緊急求救】長者 ${elderId}\n${message}\n時間：${formatTaipeiTime(tsMs)}`);

    try {
      await raiseAlert(elderId, {
        type: ALERT_TYPE.SOS,
        severity: SEVERITY.CRITICAL,
        title: "緊急求救",
        message,
        latitude: hasCoord ? lat : null,
        longitude: hasCoord ? lng : null,
        createdAtMs: tsMs,
      });
    } finally {
      await linePromise;
    }

    return null;
  });

// 4. 定時提醒檢查（Firestore reminders）

// epoch 毫秒 -> 台灣時間的時分、星期、日期
function taipeiParts(ms) {
  const d = new Date(ms + TAIPEI_OFFSET_MS);
  return {
    minuteOfDay: d.getUTCHours() * 60 + d.getUTCMinutes(),
    weekday: d.getUTCDay(),
    date: d.getUTCDate(),
  };
}

// 週期性提醒在 (fromMs, nowMs] 之間是否到期
function isRecurringDue(reminder, fromMs, nowMs) {
  const schedMs = reminder.scheduledTime.toMillis();
  if (schedMs > nowMs) return false; // 尚未開始

  const sched = taipeiParts(schedMs);
  // 視窗最多 10 分鐘，逐分鐘比對就好
  for (let t = nowMs; t > fromMs; t -= 60 * 1000) {
    const cur = taipeiParts(t);
    if (cur.minuteOfDay !== sched.minuteOfDay) continue;
    switch (reminder.recurringPattern) {
      case "daily":
        return true;
      case "weekly":
        if (cur.weekday === sched.weekday) return true;
        break;
      case "monthly":
        if (cur.date === sched.date) return true;
        break;
      default:
        break;
    }
  }
  return false;
}

exports.scheduledReminderCheck = functions.pubsub
  .schedule(`every ${REMINDER_CHECK_MINUTES} minutes`)
  .timeZone("Asia/Taipei")
  .onRun(async () => {
    const nowMs = Date.now();
    const fromMs = nowMs - REMINDER_LOOKBACK_MS;

    // 單次提醒：scheduledTime 落在回溯視窗內
    const oneTimeSnap = await firestore
      .collection(COL.REMINDERS)
      .where("scheduledTime", ">", Timestamp.fromMillis(fromMs))
      .where("scheduledTime", "<=", Timestamp.fromMillis(nowMs))
      .get();

    // 週期性提醒：逐筆判斷時間
    const recurringSnap = await firestore
      .collection(COL.REMINDERS)
      .where("isRecurring", "==", true)
      .get();

    const due = new Map();
    oneTimeSnap.forEach((doc) => {
      const r = doc.data();
      if (r.isRecurring === true || r.isCompleted === true) return;
      due.set(doc.id, { ref: doc.ref, data: r });
    });
    recurringSnap.forEach((doc) => {
      const r = doc.data();
      if (!(r.scheduledTime instanceof Timestamp)) return;
      if (isRecurringDue(r, fromMs, nowMs)) {
        due.set(doc.id, { ref: doc.ref, data: r });
      }
    });

    let sent = 0;
    for (const { ref, data } of due.values()) {
      // 去重：回溯視窗內已通知過則略過
      const last = data.lastNotifiedAt;
      if (last instanceof Timestamp && nowMs - last.toMillis() < REMINDER_LOOKBACK_MS) {
        continue;
      }
      if (!data.userId) continue;

      const title = `提醒：${data.title || "排程提醒"}`;
      const body = data.description || "時間到了，請留意長者的排程事項。";
      await notifyCaregivers(data.userId, title, body, {
        reminderId: ref.id,
        type: "reminder",
        reminderType: data.type || "other",
      });
      await ref.update({ lastNotifiedAt: Timestamp.fromMillis(nowMs) });
      sent++;
    }

    console.log(`提醒檢查完成：共 ${due.size} 筆到期，已推播 ${sent} 筆`);
    return null;
  });

// 5. Callable：手動健康狀態檢查

exports.manualHealthCheck = functions.https.onCall(async (data, context) => {
  if (!context.auth) {
    throw new functions.https.HttpsError("unauthenticated", "必須登入才能執行此操作");
  }

  const elderId = data && data.userId;
  if (typeof elderId !== "string" || elderId.length === 0) {
    throw new functions.https.HttpsError("invalid-argument", "必須提供 userId");
  }

  // 僅允許負責此長者的照護者查詢
  const cgDoc = await firestore.collection(COL.CAREGIVERS).doc(context.auth.uid).get();
  const elderIds = cgDoc.exists ? (cgDoc.get("elderIds") || []) : [];
  if (!Array.isArray(elderIds) || !elderIds.includes(elderId)) {
    throw new functions.https.HttpsError("permission-denied", "您沒有權限查詢此長者的資料");
  }

  const latestSnap = await rtdb.ref(`users/${elderId}/latest`).once("value");
  const latest = latestSnap.val();
  if (!latest) {
    return { status: "no_data", message: "找不到健康數據" };
  }

  const anomalies = [];
  const hr = toNumber(latest.heartRate, 0);
  const spO2 = toNumber(latest.spO2, 0);
  if (latest.healthValid !== false) {
    if (hr > 0 && (hr < HEART_RATE_MIN || hr > HEART_RATE_MAX)) {
      anomalies.push({ type: ALERT_TYPE.ABNORMAL_HEART_RATE, label: "心率", value: hr });
    }
    if (spO2 > 0 && spO2 < SPO2_MIN) {
      anomalies.push({ type: ALERT_TYPE.LOW_SPO2, label: "血氧", value: spO2 });
    }
  }

  return {
    status: anomalies.length > 0 ? "anomaly_detected" : "normal",
    latest,
    anomalies,
    checkedAt: new Date().toISOString(),
  };
});

// 6. 電子圍欄同步：Firestore geofences → RTDB /users/{elderId}/geofences（給 ESP32 下載）

exports.onGeofenceWrite = functions.firestore
  .document(`${COL.GEOFENCES}/{fenceId}`)
  .onWrite(async (change) => {
    const before = change.before.exists ? change.before.data() : {};
    const after = change.after.exists ? change.after.data() : {};

    // userId 改變時，新舊兩位長者都要重新同步
    const elderIds = new Set(
      [before.userId, after.userId].filter((id) => typeof id === "string" && id.length > 0)
    );

    for (const elderId of elderIds) {
      const snap = await firestore
        .collection(COL.GEOFENCES)
        .where("userId", "==", elderId)
        .where("isActive", "==", true)
        .get();

      const zones = {};
      snap.forEach((doc) => {
        const f = doc.data();
        const lat = toNumber(f.centerLatitude, NaN);
        const lng = toNumber(f.centerLongitude, NaN);
        const radius = toNumber(f.radiusMeters, 0);
        if (!isValidCoord(lat, lng) || radius <= 0) return;
        zones[doc.id] = { lat, lng, radius };
      });

      await rtdb
        .ref(`users/${elderId}/geofences`)
        .set(Object.keys(zones).length > 0 ? zones : null);
      console.log(`長者 ${elderId} 圍欄已同步：${Object.keys(zones).length} 個`);
    }
    return null;
  });

// 7. 照護者綁定：App 建立 bindRequests/{uid}，配對碼與裝置登記的相同才加入 elderIds
//    裝置開機時會把 config.h 的 PAIRING_CODE 寫到 RTDB /users/{elderId}/device/pairingCode

const BIND_MAX_FAILS = 5;                 // 同一位長者在時間窗內最多失敗次數
const BIND_FAIL_WINDOW_MS = 10 * 60 * 1000; // 10 分鐘

function sameCode(a, b) {
  const crypto = require("crypto");
  const ba = Buffer.from(String(a));
  const bb = Buffer.from(String(b));
  return ba.length === bb.length && crypto.timingSafeEqual(ba, bb);
}

exports.onBindRequestCreate = functions.firestore
  .document(`${COL.BIND_REQUESTS}/{uid}`)
  .onCreate(async (snap, context) => {
    const uid = context.params.uid;
    const { elderId, pairingCode } = snap.data() || {};

    const reject = (reason) => snap.ref.update({
      status: "rejected",
      reason,
      pairingCode: FieldValue.delete(),
    });

    if (typeof elderId !== "string" || !elderId || typeof pairingCode !== "string" || !pairingCode) {
      return reject("資料格式錯誤");
    }

    // 失敗太多次先擋掉，避免被猜配對碼
    const attemptsRef = rtdb.ref(`bindAttempts/${elderId}`);
    const attempts = (await attemptsRef.once("value")).val() || {};
    const nowMs = Date.now();
    const inWindow = attempts.windowStart && nowMs - attempts.windowStart < BIND_FAIL_WINDOW_MS;
    if (inWindow && attempts.fails >= BIND_MAX_FAILS) {
      return reject("嘗試次數過多，請 10 分鐘後再試");
    }

    const deviceCode = (await rtdb.ref(`users/${elderId}/device/pairingCode`).once("value")).val();
    if (!deviceCode || !sameCode(deviceCode, pairingCode)) {
      await attemptsRef.transaction((cur) => {
        const c = cur || {};
        if (!c.windowStart || Date.now() - c.windowStart >= BIND_FAIL_WINDOW_MS) {
          return { windowStart: Date.now(), fails: 1 };
        }
        return { windowStart: c.windowStart, fails: (c.fails || 0) + 1 };
      });
      return reject(deviceCode ? "配對碼錯誤" : "找不到這位長者的裝置，請先讓裝置開機連上網路");
    }

    await firestore.collection(COL.CAREGIVERS).doc(uid).set({
      elderIds: FieldValue.arrayUnion(elderId),
      updatedAt: FieldValue.serverTimestamp(),
    }, { merge: true });
    await attemptsRef.remove();
    await snap.ref.delete(); // 綁定完成，不保留配對碼
    console.log(`照護者 ${uid} 已綁定長者 ${elderId}`);
    return null;
  });
