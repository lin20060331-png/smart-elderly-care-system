/*
 * network.cpp - 網路模組實作：WiFi + 校時 + Firebase（REST API）+ LINE（Messaging API）
 */

// timestamp 是 Unix 毫秒，超過 32 位元
#define ARDUINOJSON_USE_LONG_LONG 1

#include "network.h"
#include "config.h"
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>

#if ENABLE_WIFI
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#endif

#define USE_FIREBASE (ENABLE_WIFI && ENABLE_FIREBASE)
#define USE_LINE (ENABLE_WIFI && ENABLE_LINE)

const char *netResultToString(NetResult result) {
  switch (result) {
    case NET_OK:             return "成功";
    case NET_DISABLED:       return "功能未啟用";
    case NET_NO_WIFI:        return "WiFi 未連線";
    case NET_CONNECT_FAILED: return "連不到伺服器";
    case NET_AUTH_FAILED:    return "金鑰或 token 錯誤";
    case NET_RATE_LIMITED:   return "請求太頻繁或額度用完";
    case NET_SEND_FAILED:    return "傳送失敗";
    case NET_THROTTLED:      return "同類型警報節流中";
    default:                 return "未知錯誤";
  }
}

// =====================================================================
// 根憑證：HTTPS 用來確認連到的是真的伺服器
// =====================================================================

#if USE_FIREBASE
// Firebase Realtime Database（*.firebaseio.com / *.firebasedatabase.app）
// GTS Root R1，有效至 2036-06-22
static const char FIREBASE_ROOT_CA[] =
"-----BEGIN CERTIFICATE-----\n"
"MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw\n"
"CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU\n"
"MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw\n"
"MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp\n"
"Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA\n"
"A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo\n"
"27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w\n"
"Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw\n"
"TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl\n"
"qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH\n"
"szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8\n"
"Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk\n"
"MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92\n"
"wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p\n"
"aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN\n"
"VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID\n"
"AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E\n"
"FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb\n"
"C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe\n"
"QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy\n"
"h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4\n"
"7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J\n"
"ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef\n"
"MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/\n"
"Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT\n"
"6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ\n"
"0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm\n"
"2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb\n"
"bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c\n"
"-----END CERTIFICATE-----\n";
#endif

#if USE_LINE
// api.line.me：DigiCert Global Root G3，有效至 2038-01-15
static const char LINE_ROOT_CA[] =
"-----BEGIN CERTIFICATE-----\n"
"MIICPzCCAcWgAwIBAgIQBVVWvPJepDU1w6QP1atFcjAKBggqhkjOPQQDAzBhMQswCQYDVQQGEwJV\n"
"UzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3d3cuZGlnaWNlcnQuY29tMSAwHgYD\n"
"VQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBHMzAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAw\n"
"MDBaMGExCzAJBgNVBAYTAlVTMRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5k\n"
"aWdpY2VydC5jb20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEczMHYwEAYHKoZIzj0C\n"
"AQYFK4EEACIDYgAE3afZu4q4C/sLfyHS8L6+c/MzXRq8NOrexpu80JX28MzQC7phW1FGfp4tn+6O\n"
"YwwX7Adw9c+ELkCDnOg/QW07rdOkFFk2eJ0DQ+4QE2xy3q6Ip6FrtUPOZ9wj/wMco+I+o0IwQDAP\n"
"BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUs9tIpPmhxdiuNkHMEWNp\n"
"Yim8S8YwCgYIKoZIzj0EAwMDaAAwZQIxAK288mw/EkrRLTnDCgmXc/SINoyIJ7vmiI1Qhadj+Z4y\n"
"3maTD/HMsQmP3Wyr+mt/oAIwOWZbwmSNuJ5Q3KjVSaLtx9zRSX8XAbjIho9OjIgrqJqpisXRAL34\n"
"VOKa5Vt8sycX\n"
"-----END CERTIFICATE-----\n";
#endif

// =====================================================================
// WiFi 與時間
// =====================================================================

#if ENABLE_WIFI

static bool wasConnected = false;
static unsigned long lastReconnectMs = 0;

static const char *const WIFI_LIST[][2] = {{WIFI_SSID, WIFI_PASSWORD}, {WIFI_SSID_2, WIFI_PASSWORD_2}};
static const int WIFI_COUNT = strlen(WIFI_PASSWORD_2) > 0 ? 2 : 1;
static int wifiIndex = 0;  // 目前在用（或正在試）的那一個

static void wifiBegin() {
  WiFi.begin(WIFI_LIST[wifiIndex][0], WIFI_LIST[wifiIndex][1]);
}

#if USE_FIREBASE
static bool deviceRegistered = false;
static unsigned long lastRegisterAttemptMs = 0;
static NetResult firebaseRegisterDevice();
#endif

bool wifiIsConnected() {
  return WiFi.status() == WL_CONNECTED;
}

static void startTimeSync() {
  // 背景校時，不會卡住；之後用 timeGetEpochMs() 判斷是否完成
  configTime(NTP_GMT_OFFSET_SEC, NTP_DAYLIGHT_OFFSET_SEC, NTP_SERVER);
}

void networkInit() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  for (int i = 0; i < WIFI_COUNT && !wifiIsConnected(); i++) {
    wifiIndex = i;
    Serial.printf("[WiFi] 連線到 %s ", WIFI_LIST[i][0]);
    if (i > 0) WiFi.disconnect();
    wifiBegin();
    unsigned long start = millis();
    while (!wifiIsConnected() && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();
  }

  if (wifiIsConnected()) {
    Serial.printf("[WiFi] 已連線，IP %s，訊號 %d dBm\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    startTimeSync();
    wasConnected = true;
  } else {
    Serial.printf("[WiFi] 連線逾時，之後每 %d 秒重試（ESP32 只支援 2.4 GHz WiFi）\n",
                  WIFI_RECONNECT_INTERVAL_MS / 1000);
  }

#if USE_LINE
  if (strcmp(LINE_CHANNEL_ACCESS_TOKEN, "YOUR_LINE_CHANNEL_ACCESS_TOKEN") == 0) {
    Serial.println("[LINE] 還沒填 LINE_CHANNEL_ACCESS_TOKEN，訊息會發送失敗");
  }
#endif
}

void networkLoop() {
  bool connected = wifiIsConnected();
  if (connected && !wasConnected) {
    Serial.printf("[WiFi] 已連線到 %s，IP %s\n", WIFI_LIST[wifiIndex][0],
                  WiFi.localIP().toString().c_str());
    startTimeSync();
  } else if (!connected && wasConnected) {
    Serial.println("[WiFi] 斷線，持續重試");
  }
  wasConnected = connected;

  if (!connected) {
    // 限制重試頻率：一次連線要好幾秒，太頻繁會打斷正在進行的連線
    if (millis() - lastReconnectMs >= WIFI_RECONNECT_INTERVAL_MS) {
      lastReconnectMs = millis();
      wifiIndex = (wifiIndex + 1) % WIFI_COUNT;
      WiFi.disconnect();
      wifiBegin();
    }
    return;
  }

#if USE_FIREBASE
  // 開機連上後把配對碼寫到 /device（照護者在 App 綁定時，Cloud Functions 會比對）
  if (!deviceRegistered && millis() - lastRegisterAttemptMs >= WIFI_RECONNECT_INTERVAL_MS) {
    lastRegisterAttemptMs = millis();
    deviceRegistered = (firebaseRegisterDevice() == NET_OK);
  }
#endif
}

#else  // ENABLE_WIFI == 0

void networkInit() {
  Serial.println("[網路] 已停用（ENABLE_WIFI = 0）：要上傳和發送的內容只印在序列埠");
}
void networkLoop() {}
bool wifiIsConnected() { return false; }

#endif // ENABLE_WIFI

static bool timeIsSynced() {
  return time(nullptr) > (time_t)NTP_VALID_EPOCH_SEC;  // 還沒校時前是 1970 年
}

uint64_t timeGetEpochMs() {
  if (!timeIsSynced()) return 0;
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000ULL + (uint64_t)(tv.tv_usec / 1000);
}

String timeGetFormatted() {
  if (!timeIsSynced()) return "";
  time_t localSec = time(nullptr) + NTP_GMT_OFFSET_SEC + NTP_DAYLIGHT_OFFSET_SEC;
  struct tm timeInfo;
  gmtime_r(&localSec, &timeInfo);
  char buf[24];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeInfo);
  return String(buf);
}

// =====================================================================
// HTTPS：Firebase 與 LINE 共用
// =====================================================================

#if USE_FIREBASE
// 定期的讀寫（PUT、GET）共用一條保持連線的 HTTPS，省掉每次約 1 秒的加密握手。
// 跌倒與求救（POST）不走這裡：每次都開新連線，不受舊連線影響，也不會因為重試而重複通知。
static WiFiClientSecure keepAliveClient;
static HTTPClient keepAliveHttp;

static int keepAliveRequest(const char *method, const String &url, const String &body,
                            String *response) {
  keepAliveClient.setCACert(FIREBASE_ROOT_CA);
  keepAliveClient.setHandshakeTimeout(HTTP_TIMEOUT_MS / 1000);
  keepAliveHttp.setReuse(true);
  keepAliveHttp.setTimeout(HTTP_TIMEOUT_MS);

  int code = -1;
  for (int attempt = 0; attempt < 2; attempt++) {
    bool reused = keepAliveClient.connected();
    if (!keepAliveHttp.begin(keepAliveClient, url)) return -1;
    if (body.length() > 0) keepAliveHttp.addHeader("Content-Type", "application/json");
    code = keepAliveHttp.sendRequest(method, body);
    if (response && code > 0) *response = keepAliveHttp.getString();
    keepAliveHttp.end();
    if (code != 200 && code != 204) keepAliveClient.stop();
    if (code > 0 || !reused) break;  // 只有舊連線已經失效時，才換新連線再試一次
  }
  return code;
}
#endif

#if USE_FIREBASE || USE_LINE
// 回傳 HTTP 狀態碼；負數表示連線失敗（含憑證驗證失敗）
static int httpsRequest(const char *method, const String &url, const char *rootCa,
                        const String &body, const char *bearerToken, String *response) {
#if USE_FIREBASE
  keepAliveClient.stop();  // 先釋放記憶體，兩條加密連線同時開可能不夠用
#endif
  WiFiClientSecure client;
  client.setCACert(rootCa);

  HTTPClient http;
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(client, url)) return -1;

  if (body.length() > 0) http.addHeader("Content-Type", "application/json");
  if (bearerToken) http.addHeader("Authorization", String("Bearer ") + bearerToken);

  int code = http.sendRequest(method, body);
  if (response && code > 0) *response = http.getString();
  http.end();
  return code;
}

static NetResult httpCodeToResult(int code) {
  if (code == 200 || code == 204) return NET_OK;
  if (code < 0) return NET_CONNECT_FAILED;
  if (code == 401 || code == 403) return NET_AUTH_FAILED;
  if (code == 429) return NET_RATE_LIMITED;
  return NET_SEND_FAILED;
}
#endif

// =====================================================================
// Firebase Realtime Database（REST API）
//   PUT  https://<host>/<path>.json?auth=<secret>   覆蓋
//   POST https://<host>/<path>.json?auth=<secret>   新增一筆（自動產生 key）
//   GET  https://<host>/<path>.json?auth=<secret>   讀取
// =====================================================================

static void addTimestamp(JsonDocument &doc, uint64_t timestampMs) {
  // 還沒校時就不放 timestamp，由 Cloud Functions 補上
  if (timestampMs > 0) doc["timestamp"] = timestampMs;
}

static NetResult firebaseWrite(const char *method, const String &path, JsonDocument &doc) {
  String body;
  serializeJson(doc, body);

#if USE_FIREBASE
  if (!wifiIsConnected()) return NET_NO_WIFI;
  String url = String("https://") + FIREBASE_HOST + path + ".json?auth=" + FIREBASE_AUTH;
  int code = strcmp(method, "PUT") == 0
                 ? keepAliveRequest(method, url + "&print=silent", body, nullptr)  // 不用回傳內容
                 : httpsRequest(method, url, FIREBASE_ROOT_CA, body, nullptr, nullptr);
  NetResult result = httpCodeToResult(code);
  if (result != NET_OK) {
    Serial.printf("[Firebase] %s %s 失敗（HTTP %d，%s）\n", method, path.c_str(), code,
                  netResultToString(result));
  }
  return result;
#else
  Serial.printf("[Firebase 未啟用] %s %s %s\n", method, path.c_str(), body.c_str());
  return NET_DISABLED;
#endif
}

NetResult firebaseSyncData(const GpsData &gps, const HealthData &health, uint32_t steps,
                           bool fallDetected, bool aiEnabled, uint64_t timestampMs) {
  const String base = FIREBASE_PATH;

  JsonDocument latest;
  addTimestamp(latest, timestampMs);
  latest["heartRate"]    = health.heartRate;  // 沒有量測時為 0
  latest["spO2"]         = health.spO2;
  latest["steps"]        = steps;
  latest["latitude"]     = gps.latitude;     // GPS 無效時是最後一次的座標（或 0）
  latest["longitude"]    = gps.longitude;
  latest["gpsValid"]     = gps.isValid;
  latest["healthValid"]  = health.isValid;
  latest["fallDetected"] = fallDetected;
  latest["aiEnabled"]    = aiEnabled;
  NetResult result = firebaseWrite("PUT", base + "/latest", latest);
  if (result != NET_OK && result != NET_DISABLED) return result;

  if (health.isValid) {
    JsonDocument doc;
    addTimestamp(doc, timestampMs);
    doc["heartRate"] = health.heartRate;
    doc["spO2"]      = health.spO2;
    doc["steps"]     = steps;
    firebaseWrite("POST", base + "/healthData", doc);
  }

  if (gps.isValid) {
    JsonDocument doc;
    addTimestamp(doc, timestampMs);
    doc["latitude"]   = gps.latitude;
    doc["longitude"]  = gps.longitude;
    doc["speed"]      = gps.speed;
    doc["satellites"] = gps.satellites;
    firebaseWrite("PUT", base + "/location", doc);
  }
  return result;
}

NetResult firebaseSendMotion(const MotionSample *samples, uint16_t count, uint32_t firstSeq,
                             uint64_t timestampMs) {
  if (count == 0) return NET_OK;
  JsonDocument doc;
  addTimestamp(doc, timestampMs);
  const MotionSample &last = samples[count - 1];
  float mag = sqrtf((float)last.x * last.x + (float)last.y * last.y + (float)last.z * last.z);
  doc["accelG"] = roundf(mag) / 100.0;  // 最新一筆的合成加速度，方便直接在 Firebase 看
  doc["seq"] = firstSeq;
  JsonArray x = doc["x"].to<JsonArray>(), y = doc["y"].to<JsonArray>(), z = doc["z"].to<JsonArray>();
  for (uint16_t i = 0; i < count; i++) {
    x.add(samples[i].x);
    y.add(samples[i].y);
    z.add(samples[i].z);
  }
  return firebaseWrite("PUT", String(FIREBASE_PATH) + "/liveMotion", doc);
}

NetResult firebaseFetchAiSwitch(bool &enabled) {
#if USE_FIREBASE
  if (!wifiIsConnected()) return NET_NO_WIFI;
  String response;
  int code = keepAliveRequest("GET", String("https://") + FIREBASE_HOST + FIREBASE_PATH +
                              "/control.json?auth=" + FIREBASE_AUTH, String(), &response);
  if (code != 200) return httpCodeToResult(code);
  JsonDocument doc;
  if (deserializeJson(doc, response)) return NET_SEND_FAILED;
  enabled = doc["aiEnabled"] | true;
  return NET_OK;
#else
  (void)enabled;
  return NET_DISABLED;
#endif
}

NetResult firebaseSendFallEvent(const GpsData &gps, float confidence, float impactG,
                                uint64_t timestampMs) {
  JsonDocument doc;
  addTimestamp(doc, timestampMs);
  doc["latitude"]   = gps.latitude;
  doc["longitude"]  = gps.longitude;
  doc["gpsValid"]   = gps.isValid;
  doc["confidence"] = confidence;
  doc["impactG"]    = impactG;
  return firebaseWrite("POST", String(FIREBASE_PATH) + "/fallEvents", doc);
}

NetResult firebaseSendSosEvent(const GpsData &gps, uint64_t timestampMs) {
  JsonDocument doc;
  addTimestamp(doc, timestampMs);
  doc["latitude"]  = gps.latitude;
  doc["longitude"] = gps.longitude;
  doc["gpsValid"]  = gps.isValid;
  return firebaseWrite("POST", String(FIREBASE_PATH) + "/sosEvents", doc);
}

#if USE_FIREBASE
static NetResult firebaseRegisterDevice() {
  JsonDocument doc;
  doc["pairingCode"] = PAIRING_CODE;
  doc["firmware"]    = FIRMWARE_VERSION;
  NetResult result = firebaseWrite("PUT", String(FIREBASE_PATH) + "/device", doc);
  if (result == NET_OK) Serial.println("[Firebase] 已登記裝置配對碼");
  return result;
}
#endif

int firebaseFetchGeofences(GeofenceZone *zones, int maxZones) {
#if USE_FIREBASE
  if (!wifiIsConnected()) return -1;

  String url = String("https://") + FIREBASE_HOST + FIREBASE_PATH + "/geofences.json?auth=" +
               FIREBASE_AUTH;
  String response;
  int code = httpsRequest("GET", url, FIREBASE_ROOT_CA, String(), nullptr, &response);
  if (code != 200) {
    Serial.printf("[Firebase] 讀取圍欄失敗（HTTP %d）\n", code);
    return -1;
  }
  response.trim();
  if (response == "null") return 0;  // 節點不存在 = App 沒有啟用中的圍欄

  // 格式：{ "<圍欄ID>": { "lat": 25.03, "lng": 121.56, "radius": 500 }, ... }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, response);
  if (err) {
    Serial.printf("[Firebase] 圍欄資料解析失敗：%s\n", err.c_str());
    return -1;
  }

  int count = 0;
  for (JsonPair kv : doc.as<JsonObject>()) {
    if (count >= maxZones) break;
    JsonObject z = kv.value().as<JsonObject>();
    double lat = z["lat"] | 0.0;
    double lng = z["lng"] | 0.0;
    double radius = z["radius"] | 0.0;
    if (radius <= 0.0 || lat < -90.0 || lat > 90.0 || lng < -180.0 || lng > 180.0) continue;
    zones[count].lat = lat;
    zones[count].lng = lng;
    zones[count].radiusM = radius;
    count++;
  }
  return count;
#else
  (void)zones;
  (void)maxZones;
  return -1;
#endif
}

// =====================================================================
// LINE Messaging API
//   POST https://api.line.me/v2/bot/message/push
//   Authorization: Bearer <LINE_CHANNEL_ACCESS_TOKEN>
//   {"to": LINE_TARGET_ID, "messages": [{"type": "text", "text": "..."}]}
// =====================================================================

#define LINE_RETRY_INTERVAL_MS 30000UL  // 發送失敗後，同類型至少隔 30 秒才重試

static bool hasSent[LINE_ALERT_TYPE_COUNT];
static unsigned long lastSentMs[LINE_ALERT_TYPE_COUNT];
static bool hasAttempted[LINE_ALERT_TYPE_COUNT];
static unsigned long lastAttemptMs[LINE_ALERT_TYPE_COUNT];

static NetResult linePush(const String &text) {
#if USE_LINE
  if (!wifiIsConnected()) return NET_NO_WIFI;

  JsonDocument doc;
  doc["to"] = LINE_TARGET_ID;
  JsonObject msg = doc["messages"].to<JsonArray>().add<JsonObject>();
  msg["type"] = "text";
  msg["text"] = text;
  String body;
  serializeJson(doc, body);

  int code = httpsRequest("POST", LINE_PUSH_URL, LINE_ROOT_CA, body, LINE_CHANNEL_ACCESS_TOKEN,
                          nullptr);
  NetResult result = httpCodeToResult(code);
  if (result == NET_OK) {
    Serial.println("[LINE] 訊息已送出");
  } else {
    Serial.printf("[LINE] 發送失敗（HTTP %d，%s）\n", code, netResultToString(result));
  }
  return result;
#else
  Serial.println("[LINE 未啟用] 原本會發送：");
  Serial.println(text);
  return NET_DISABLED;
#endif
}

// 有節流的警報：同類型 5 分鐘最多成功一次，失敗後 30 秒才重試
static NetResult lineSendThrottled(LineAlertType type, const String &text) {
  unsigned long now = millis();
  if (hasSent[type] && now - lastSentMs[type] < ALERT_THROTTLE_MS) return NET_THROTTLED;
  if (hasAttempted[type] && now - lastAttemptMs[type] < LINE_RETRY_INTERVAL_MS) {
    return NET_THROTTLED;
  }

  hasAttempted[type] = true;
  lastAttemptMs[type] = now;
  NetResult result = linePush(text);
  if (result == NET_OK || result == NET_DISABLED) {  // 停用時也照節流規則，序列埠才不會洗版
    hasSent[type] = true;
    lastSentMs[type] = now;
  }
  return result;
}

static String locationLines(const GpsData &gps) {
  if (!gps.isValid) return "位置：GPS 無定位\n";
  String lat = String(gps.latitude, 6);
  String lng = String(gps.longitude, 6);
  return "位置：" + lat + ", " + lng + "\nGoogle Maps：https://maps.google.com/?q=" + lat + "," +
         lng + "\n";
}

NetResult lineSendFallAlert(const GpsData &gps, const String &timestamp, float confidence,
                            float impactG) {
  String msg = "🚨【跌倒警報】\n";
  msg += "使用者 " + String(USER_ID) + " 偵測到跌倒，" + String(FALL_CANCEL_WINDOW_MS / 1000) +
         " 秒內沒有按下取消！\n";
  msg += "時間：" + timestamp + "\n";
  msg += "衝擊加速度：" + String(impactG, 2) + " g\n";
  if (confidence >= 0.0f) msg += "AI 信心度：" + String(confidence, 2) + "\n";
  msg += locationLines(gps);
  msg += "請立即確認安全狀況！";
  return linePush(msg);  // 不節流
}

NetResult lineSendSosAlert(const GpsData &gps, const String &timestamp) {
  String msg = "🆘【緊急求救】\n";
  msg += "使用者 " + String(USER_ID) + " 按下了求救按鈕！\n";
  msg += "時間：" + timestamp + "\n";
  msg += locationLines(gps);
  msg += "請立即聯絡或前往確認！";
  return linePush(msg);  // 不節流
}

NetResult lineSendHealthAlert(LineAlertType type, const String &message, const GpsData &gps,
                              const String &timestamp) {
  String msg = "🏥【健康異常警報】\n";
  msg += "使用者 " + String(USER_ID) + "\n";
  msg += "時間：" + timestamp + "\n";
  msg += message + "\n";
  if (gps.isValid) msg += locationLines(gps);
  msg += "請關注使用者健康狀況！";
  return lineSendThrottled(type, msg);
}

NetResult lineSendGeofenceAlert(const GpsData &gps, const String &timestamp) {
  String msg = "📍【圍欄越界警報】\n";
  msg += "使用者 " + String(USER_ID) + " 已離開安全範圍！\n";
  msg += "時間：" + timestamp + "\n";
  msg += locationLines(gps);
  msg += "請確認使用者是否安全！";
  return lineSendThrottled(LINE_ALERT_GEOFENCE, msg);
}
