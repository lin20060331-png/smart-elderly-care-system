/*
 * 實機資料網頁的本機伺服器（不需安裝任何套件）
 *
 * 執行：雙擊「開啟實機網頁.bat」，或在這個資料夾執行 node server.js
 *
 * - 只接受這台電腦連線（127.0.0.1），其他裝置打不開
 * - 資料庫密鑰從 esp32/smart_care_system/secrets.h 讀取，只留在這支程式裡，不會傳給網頁
 * - 只會寫入一個地方：/users/<USER_ID>/control（網頁上的 AI 開關），其他都只讀
 */
const http = require('http');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const PORT = 5178;
const ROOT = path.join(__dirname, '..');
const FIRMWARE = path.join(ROOT, 'esp32', 'smart_care_system');
const FIELD_TEST = path.join(ROOT, 'ai_model', 'field_test');
const ONLINE_MS = 30000;      // 裝置每 10 秒上傳一次，超過 30 秒沒更新就算離線
const CACHE_MS = 900;         // 開多個分頁時不重複讀資料庫

class UserError extends Error {}

function readText(file) {
  try { return fs.readFileSync(file, 'utf8').replace(/^\uFEFF/, ''); } catch { return ''; }
}

// 讀 #define 的值：secrets.h 優先，沒有才看 config.h（和韌體一樣）
function readDefines() {
  const files = [readText(path.join(FIRMWARE, 'secrets.h')), readText(path.join(FIRMWARE, 'config.h'))];
  return (name) => {
    for (const text of files) {
      const m = text.match(new RegExp(`^[ \\t]*#define[ \\t]+${name}[ \\t]+(?:"([^"\\n]*)"|(\\S+))`, 'm'));
      if (m) return m[1] !== undefined ? m[1] : m[2];
    }
    return undefined;
  };
}

const num = (v) => (typeof v === 'number' && Number.isFinite(v) ? v : null);

// 網址裡有密鑰，只能在這支程式內使用，不可以印出來或傳給網頁
function firebaseUrl(def, node, query = '') {
  const host = def('FIREBASE_HOST');
  const key = def('FIREBASE_AUTH');
  if (!host || !/^[\w.-]+$/.test(host)) throw new UserError('config.h 的 FIREBASE_HOST 沒有設定好。');
  if (!key || key.startsWith('YOUR_')) throw new UserError('secrets.h 還沒填 FIREBASE_AUTH（資料庫密鑰）。');
  return `https://${host}/users/${encodeURIComponent(def('USER_ID') || 'U001')}/${node}.json?${query}auth=${encodeURIComponent(key)}`;
}

async function firebaseRequest(url, options = {}) {
  let res;
  try {
    res = await fetch(url, { signal: AbortSignal.timeout(8000), ...options });
  } catch {
    throw new UserError('連不到 Firebase，請確認電腦有網路。');  // 不印原始錯誤，避免帶出密鑰
  }
  if (res.status === 401 || res.status === 403) throw new UserError('Firebase 拒絕存取，請確認 secrets.h 的 FIREBASE_AUTH。');
  if (!res.ok) throw new UserError(`Firebase 回應錯誤（HTTP ${res.status}）。`);
  return res.json();
}

function settings(def) {
  return {
    userId: def('USER_ID') || 'U001',
    impactG: parseFloat(def('FALL_THRESHOLD_G')) || null,
    gyroDps: parseFloat(def('FALL_GYRO_THRESHOLD_DPS')) || null,
    aiThreshold: parseFloat(def('TFLITE_CONFIDENCE_THRESHOLD')) || null,
    cancelSec: (parseInt(def('FALL_CANCEL_WINDOW_MS'), 10) || 0) / 1000 || null,
  };
}

let cache = { at: 0, promise: null };
function loadLive() {
  if (cache.promise && Date.now() - cache.at < CACHE_MS) return cache.promise;
  const promise = (async () => {
    const def = readDefines();
    const recent = 'orderBy=%22%24key%22&limitToLast=200&';
    const [latest, falls, sos, control] = await Promise.all([
      ['latest'], ['fallEvents', recent], ['sosEvents', recent], ['control'],
    ].map((node) => firebaseRequest(firebaseUrl(def, ...node))));
    const list = (o) => Object.entries(o || {}).filter(([, v]) => v && num(v.timestamp));
    const real = list(falls).filter(([, v]) => !v.note);   // 有 note 的是用指令寫入的測試資料，不是裝置送的
    const lastSeen = latest ? num(latest.timestamp) : null;
    const now = Date.now();
    return {
      now,
      device: {
        lastSeen, online: lastSeen !== null && now - lastSeen < ONLINE_MS,
        ai: latest && typeof latest.aiEnabled === 'boolean' ? latest.aiEnabled : null,  // 裝置實際的狀態
      },
      wantedAi: !(control && control.aiEnabled === false),                              // 網頁上選的，沒選過就是開
      falls: real.map(([id, v]) => ({
        id, time: v.timestamp, impactG: num(v.impactG),
        confidence: num(v.confidence) !== null && v.confidence >= 0 ? v.confidence : null,
      })),
      sos: list(sos).map(([id, v]) => ({ id, time: v.timestamp })),
      hiddenTests: list(falls).length - real.length,
      settings: settings(def),
    };
  })();
  cache = { at: Date.now(), promise };
  promise.catch(() => { cache = { at: 0, promise: null }; });
  return promise;
}

async function setAi(enabled) {
  await firebaseRequest(firebaseUrl(readDefines(), 'control'), {
    method: 'PUT', headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ aiEnabled: enabled, timestamp: Date.now() }),
  });
  cache = { at: 0, promise: null };
}

// ---------- 即時加速度：Firebase 一有新資料就轉給網頁 ----------
const viewers = new Set();
let motionHistory = [];     // 最近的幾段，剛打開的網頁可以馬上看到曲線
let motionAbort = null;
let motionRunning = false;

const isWave = (a, n) => Array.isArray(a) && a.length === n && a.every(Number.isFinite);
function onMotion(m) {
  if (!m || !num(m.timestamp) || !Number.isInteger(m.seq) || !Array.isArray(m.x) || m.x.length > 1000) return;
  if (!isWave(m.x, m.x.length) || !isWave(m.y, m.x.length) || !isWave(m.z, m.x.length)) return;
  const part = { timestamp: m.timestamp, seq: m.seq, x: m.x, y: m.y, z: m.z };
  motionHistory = motionHistory.filter((p) => m.timestamp - p.timestamp < 25000 && p.timestamp < m.timestamp);
  motionHistory.push(part);
  for (const res of viewers) sendMotion(res, part);
}
function sendMotion(res, part) {
  res.write(`data: ${JSON.stringify({ ...part, age: Date.now() - part.timestamp })}\n\n`);
}

// 有人看網頁時才接收，關掉網頁就停止，不浪費流量
async function receiveMotion() {
  if (motionRunning) return;
  motionRunning = true;
  while (viewers.size) {
    motionAbort = new AbortController();
    let wait = 3000;
    try {
      const res = await fetch(firebaseUrl(readDefines(), 'liveMotion'),
        { headers: { Accept: 'text/event-stream' }, signal: motionAbort.signal });
      if (res.ok) {
        wait = 300;  // 原本連得好好的才斷線：馬上重連，趕在下一段蓋掉之前
        const decoder = new TextDecoder();
        let text = '';
        for await (const chunk of res.body) {
          text += decoder.decode(chunk, { stream: true });
          for (let end; (end = text.indexOf('\n\n')) >= 0; text = text.slice(end + 2)) {
            const [, event, data] = text.slice(0, end).match(/^event: (\S+)\ndata: (.*)$/s) || [];
            if (event !== 'put') continue;
            const body = JSON.parse(data);
            if (body.path === '/') onMotion(body.data);
          }
        }
      }
    } catch { /* 斷線或沒網路：等一下再連，錯誤訊息由 /api/live 負責顯示 */ }
    if (viewers.size) await new Promise((r) => setTimeout(r, wait));
  }
  motionRunning = false;
}

function addViewer(req, res) {
  res.writeHead(200, { 'Content-Type': 'text/event-stream; charset=utf-8', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' });
  res.write('retry: 2000\n\n');
  motionHistory.forEach((part) => sendMotion(res, part));
  viewers.add(res);
  receiveMotion();
  req.on('close', () => { viewers.delete(res); if (!viewers.size && motionAbort) motionAbort.abort(); });
}

async function readBody(req) {
  let text = '';
  for await (const chunk of req) { text += chunk; if (text.length > 1000) break; }
  try { return JSON.parse(text); } catch { return null; }
}

// 讀 ai_model/field_test 裡的實測紀錄（每個日期一組 _summary.csv 與 _windows.csv）
function loadTrials() {
  const rows = (file) => readText(file).split(/\r?\n/).slice(1).filter(Boolean).map((l) => l.split(','));
  let files = [];
  try { files = fs.readdirSync(FIELD_TEST).filter((f) => f.endsWith('_summary.csv')).sort(); } catch { /* 還沒有實測 */ }
  const trials = [];
  for (const f of files) {
    const date = f.replace('_summary.csv', '');
    const samples = {};
    for (const r of rows(path.join(FIELD_TEST, `${date}_windows.csv`))) {
      (samples[r[0]] = samples[r[0]] || []).push(r.slice(1, 5).map(Number));  // 時間、ax、ay、az
    }
    for (const r of rows(path.join(FIELD_TEST, f))) {
      trials.push({
        id: `${date}-${r[0]}`, date, no: r[0], action: r[1], triggered: r[2] === '是',
        impactG: r[3] ? Number(r[3]) : null, confidence: r[5] ? Number(r[5]) : null,
        aiFall: r[6] === '跌倒', thresholdFall: r[7] === '跌倒', samples: samples[r[0]] || [],
      });
    }
  }
  return { trials };
}

function sendJson(res, status, body) {
  res.writeHead(status, { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff' });
  res.end(JSON.stringify(body));
}

const server = http.createServer(async (req, res) => {
  // 只接受本機網址，避免別的網站借用瀏覽器來讀資料
  if (![`localhost:${PORT}`, `127.0.0.1:${PORT}`].includes(req.headers.host)) { res.writeHead(403); return res.end(); }
  const url = req.url.split('?')[0];
  try {
    if (req.method === 'POST' && url === '/api/ai') {
      // 只接受這個網頁自己送出的請求，其他網站不能幫你切換
      if (req.headers.origin !== `http://${req.headers.host}` || req.headers['content-type'] !== 'application/json') { res.writeHead(403); return res.end(); }
      const body = await readBody(req);
      if (!body || typeof body.enabled !== 'boolean') { res.writeHead(400); return res.end(); }
      await setAi(body.enabled);
      console.log(`${new Date().toLocaleTimeString('zh-TW', { hour12: false })} 網頁${body.enabled ? '開啟' : '關閉'} AI`);
      return sendJson(res, 200, { ok: true });
    }
    if (req.method !== 'GET') { res.writeHead(405); return res.end(); }
    if (url === '/api/motion') return addViewer(req, res);
    if (url === '/') {
      res.writeHead(200, {
        'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff',
        'Content-Security-Policy': "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline' https://fonts.googleapis.com; font-src https://fonts.gstatic.com; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'",
      });
      return res.end(fs.readFileSync(path.join(__dirname, 'index.html')));
    }
    if (url === '/api/live') return sendJson(res, 200, await loadLive());
    if (url === '/api/trials') return sendJson(res, 200, loadTrials());
    res.writeHead(404); res.end();
  } catch (e) {
    if (!(e instanceof UserError)) console.error('[錯誤]', e.message);
    sendJson(res, 502, { error: e instanceof UserError ? e.message : '讀取資料時發生錯誤。' });
  }
});

const PAGE = `http://localhost:${PORT}/`;
function openPage() {
  if (process.argv.includes('--no-open')) return;
  if (process.platform === 'win32') spawn('cmd', ['/c', 'start', '', PAGE], { stdio: 'ignore', detached: true }).unref();
}

server.on('error', (e) => {
  if (e.code === 'EADDRINUSE') { console.log(`網頁已經在執行，直接打開 ${PAGE}`); openPage(); return; }
  console.error('無法啟動：', e.message); process.exitCode = 1;
});
server.listen(PORT, '127.0.0.1', () => {
  console.log(`實機資料網頁：${PAGE}\n展示時請不要關閉這個視窗，關閉後網頁就不會更新。`);
  openPage();
});
