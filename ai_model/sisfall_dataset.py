"""
SisFall 資料集載入與切窗

SisFall（Sucerquia et al., Sensors 2017, doi:10.3390/s17010198）：
38 位受試者（23 位年輕人 SA01–SA23、15 位長者 SE01–SE15），腰部配戴裝置，
200 Hz，19 種日常動作（D01–D19）與 15 種跌倒（F01–F15）。
每列 9 欄：ADXL345 (x, y, z)、ITG3200 (x, y, z)、MMA8451Q (x, y, z)，原始整數值。
這裡只用 ADXL345 加速度與 ITG3200 陀螺儀，對應 MPU6050 的 6 軸。

切窗方式跟韌體 fall_detection.cpp 一樣：
  1. 降頻到 50 Hz（每 4 筆取平均）
  2. 合成加速度 > FALL_THRESHOLD_G 或合成角速度 > FALL_GYRO_THRESHOLD_DPS 時觸發
  3. 觸發點之後再收 POST_IMPACT_SAMPLES 筆，取最後 WINDOW_SIZE 筆當一個窗口
所以模型訓練時看到的窗口，跟裝置上真正會送進模型的窗口是同一種。

標籤：
  - 跌倒檔（F）：取包含最大衝擊的那一次觸發，標為 1
  - 日常動作檔（D）：每一次觸發都標為 0（這些就是裝置上會造成誤報的情況）
"""

import os
import re
import numpy as np

SOURCE_HZ = 200
TARGET_HZ = 50
DECIMATE = SOURCE_HZ // TARGET_HZ  # 4
GRAVITY_MS2 = 9.80665

# SisFall 說明文件給的換算：ADXL345 ±16 g、13 bit；ITG3200 ±2000 °/s、16 bit
ADXL345_G_PER_LSB = (2 * 16) / (2 ** 13)
ITG3200_DPS_PER_LSB = (2 * 2000) / (2 ** 16)

# 與 esp32/smart_care_system/config.h 一致
FALL_THRESHOLD_G = 2.5
FALL_GYRO_THRESHOLD_DPS = 300.0
WINDOW_SIZE = 50
POST_IMPACT_SAMPLES = 25
# 日常動作檔內，兩次觸發至少間隔幾筆才算新的一次（1 秒）
ADL_REARM_SAMPLES = TARGET_HZ

FILE_RE = re.compile(r"^([DF]\d{2})_(S[AE]\d{2})_R(\d{2})\.txt$")

# SisFall 裝置的軸向 → 模型用的軸向（ax, ay, az），每項是 (來源軸索引, 正負號)。
# 模型（與韌體）假設裝置直立時 az ≈ +1g（MPU6050 Z 軸朝上）。
# SisFall 直立時 ADXL345 的 y 讀到約 -1g（y 軸朝下，已用 SA01 走路資料確認），
# 所以繞 x 軸轉 90°：(x, y, z) → (x, z, -y)，保持右手座標系，陀螺儀用同一組轉換。
AXIS_MAP = ((0, 1.0), (2, 1.0), (1, -1.0))


def _read_raw(path):
    """讀一個 SisFall txt，回傳 (N, 6)：ADXL345 xyz + ITG3200 xyz 的原始值。"""
    rows = []
    with open(path, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            line = line.strip().rstrip(";")
            if not line:
                continue
            parts = line.split(",")
            if len(parts) < 6:
                continue
            rows.append([float(p) for p in parts[:6]])
    return np.asarray(rows, dtype=np.float64)


def load_recording(path):
    """回傳 50 Hz、(N, 6) 的 (ax, ay, az, gx, gy, gz)：加速度 m/s²、角速度 °/s。"""
    raw = _read_raw(path)
    acc = raw[:, 0:3] * ADXL345_G_PER_LSB * GRAVITY_MS2
    gyr = raw[:, 3:6] * ITG3200_DPS_PER_LSB

    acc = np.stack([acc[:, i] * s for i, s in AXIS_MAP], axis=1)
    gyr = np.stack([gyr[:, i] * s for i, s in AXIS_MAP], axis=1)
    data = np.concatenate([acc, gyr], axis=1)

    n = (len(data) // DECIMATE) * DECIMATE
    return data[:n].reshape(-1, DECIMATE, 6).mean(axis=1)


def _trigger_mask(data):
    acc_g = np.linalg.norm(data[:, 0:3], axis=1) / GRAVITY_MS2
    gyro = np.linalg.norm(data[:, 3:6], axis=1)
    return (acc_g > FALL_THRESHOLD_G) | (gyro > FALL_GYRO_THRESHOLD_DPS), acc_g


def _window_at(data, trigger_idx):
    """跟韌體一樣：觸發點後再收 POST_IMPACT_SAMPLES 筆，取最後 WINDOW_SIZE 筆。"""
    end = trigger_idx + POST_IMPACT_SAMPLES + 1
    start = end - WINDOW_SIZE
    if start < 0 or end > len(data):
        return None
    return data[start:end]


def trigger_windows(data, rearm=ADL_REARM_SAMPLES):
    """依序模擬韌體觸發，回傳每次觸發的 (觸發索引, 窗口)。"""
    mask, _ = _trigger_mask(data)
    out = []
    i = 0
    while i < len(data):
        if mask[i]:
            w = _window_at(data, i)
            if w is not None:
                out.append((i, w))
            i += POST_IMPACT_SAMPLES + 1 + rearm
        else:
            i += 1
    return out


def fall_window(data):
    """跌倒檔：取最大衝擊前（1 秒內）的第一次觸發，模擬裝置在跌倒時觸發。"""
    mask, acc_g = _trigger_mask(data)
    peak = int(np.argmax(acc_g))
    lo = max(0, peak - TARGET_HZ)
    idx = np.flatnonzero(mask[lo:peak + 1])
    if len(idx) == 0:
        return None  # 這次跌倒沒有達到觸發閾值，裝置也不會送進模型
    return _window_at(data, lo + int(idx[0]))


def find_recordings(root):
    """遞迴找出所有 SisFall 檔，回傳 [(路徑, 活動代碼, 受試者)]。"""
    recs = []
    for dirpath, _, files in os.walk(root):
        for name in files:
            m = FILE_RE.match(name)
            if m:
                recs.append((os.path.join(dirpath, name), m.group(1), m.group(2)))
    recs.sort()
    return recs


def build_dataset(root):
    """
    回傳 dict：
      X (n, 300)、y (n,)、groups (n,) 受試者代碼、trial (n,) 窗口屬於第幾個試驗，
      trials：每個試驗的 (受試者, 活動代碼, 是否跌倒)，用來算系統層級的偵測率與誤報率。
    """
    recs = find_recordings(root)
    if not recs:
        raise FileNotFoundError(f"在 {root} 找不到 SisFall 檔案（例如 D01_SA01_R01.txt）")

    X, y, groups, trial_idx, trials = [], [], [], [], []
    for path, activity, subject in recs:
        data = load_recording(path)
        is_fall = activity.startswith("F")
        t = len(trials)
        trials.append((subject, activity, int(is_fall)))
        windows = [fall_window(data)] if is_fall else [w for _, w in trigger_windows(data)]
        for w in windows:
            if w is None:
                continue
            X.append(w.flatten())
            y.append(1 if is_fall else 0)
            groups.append(subject)
            trial_idx.append(t)

    return {
        "X": np.asarray(X, dtype=np.float32),
        "y": np.asarray(y, dtype=np.float32),
        "groups": np.asarray(groups),
        "trial": np.asarray(trial_idx),
        "trials": trials,
    }
