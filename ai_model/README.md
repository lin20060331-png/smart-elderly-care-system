# 跌倒偵測模型

用 TensorFlow 訓練，轉成 TFLite 後以 TensorFlow Lite for Microcontrollers 跑在 ESP32 上。

## 模型規格

- 輸入：50 個時間樣本 x 6 軸感測器數據 (ax, ay, az, gx, gy, gz) = 300 個特徵（float32）
- 取樣率：50 Hz（窗口長度 1 秒），與 ESP32 `config.h` 的 `IMU_SAMPLE_RATE_HZ` 一致
- 單位：加速度 m/s²、角速度 度/秒
- 前處理：Z-score 標準化（StandardScaler），平均值與標準差會一併匯出到 C 標頭檔
- 輸出：跌倒機率 (0.0 ~ 1.0)
- 架構：全連接神經網路 (Dense 64 → 32 → 16 → 1)
- 格式：float32 TFLite（約 90 KB）。**不使用 float16 或動態範圍量化**，因為 TFLite Micro 不支援這些運算子

## 環境建置

需使用 Python 3.9 ~ 3.12（TensorFlow 2.15 ~ 2.19 的支援範圍）。

```bash
pip install -r requirements.txt
```

## 訓練模型

```bash
cd ai_model
python train_fall_detection.py
```

訓練完成後會產生以下檔案：

| 檔案 | 說明 |
|------|------|
| `ai_model/fall_detection_model.keras` | Keras 3 模型（`.keras` 格式） |
| `ai_model/fall_detection.tflite` | float32 TFLite 模型 |
| `ai_model/scaler_params.npz` | 標準化參數（mean、scale、window_size、num_axes） |
| `esp32/smart_care_system/fall_detection_model.h` | C 標頭檔（模型 + 標準化參數），直接輸出到 ESP32 專案資料夾 |

## 產生流程與命名對照

```
train_fall_detection.py
  ├─ fall_detection_model.keras
  ├─ fall_detection.tflite ─┐
  └─ scaler_params.npz ─────┤
                            ▼
                 convert_to_header.py（訓練腳本會自動呼叫）
                            ▼
        esp32/smart_care_system/fall_detection_model.h
```

標頭檔中的名稱固定如下（ESP32 `fall_detection.cpp` 依此引用，請勿更改）：

| 名稱 | 型別 | 說明 |
|------|------|------|
| `FALL_MODEL_WINDOW_SIZE` / `FALL_MODEL_NUM_AXES` / `FALL_MODEL_INPUT_SIZE` | 巨集 | 50 / 6 / 300 |
| `fall_detection_model[]` | `const unsigned char`（16 位元組對齊） | TFLite 模型內容 |
| `fall_detection_model_len` | `const unsigned int` | 模型位元組數 |
| `fall_detection_scaler_mean[]` | `const float[300]` | 每個特徵的平均值 |
| `fall_detection_scaler_std[]` | `const float[300]` | 每個特徵的標準差 |

## 單獨轉換 TFLite 為 C 標頭檔

若已有 `fall_detection.tflite` 與 `scaler_params.npz`，可直接重新產生標頭檔（預設路徑皆可省略）：

```bash
cd ai_model
python convert_to_header.py
# 等同於：
python convert_to_header.py fall_detection.tflite ../esp32/smart_care_system/fall_detection_model.h --scaler scaler_params.npz
```

## ESP32 部署步驟

1. 執行訓練腳本（或 `convert_to_header.py`），確認 `esp32/smart_care_system/fall_detection_model.h` 已產生
2. 以 Arduino IDE 開啟 `esp32/smart_care_system/smart_care_system.ino` 並安裝 `TensorFlowLite_ESP32` 函式庫
3. 編譯上傳即可。`fall_detection.cpp` 透過 `#if __has_include("fall_detection_model.h")` 自動啟用 AI 模型：
   - 找到標頭檔：啟用「閾值篩選 + AI 確認」兩階段偵測
   - 找不到標頭檔：AI 功能停用（序列埠會顯示提示），自動退回純閾值偵測，仍可正常編譯
4. 韌體端的前處理（已實作於 `fall_detection.cpp`）：
   - 以 50 Hz 讀取 MPU6050，存入 50 筆的環形緩衝區
   - 加速度由 g 轉為 m/s²（乘以 9.80665），角速度維持 度/秒
   - 依時間由舊到新展平，`input[i] = (x[i] - fall_detection_scaler_mean[i]) / fall_detection_scaler_std[i]`
   - tensor arena 大小由 `config.h` 的 `TFLITE_ARENA_SIZE`（24 KB）設定
5. 推論結果判讀：
   - 輸出值 ≥ `TFLITE_CONFIDENCE_THRESHOLD`（預設 0.7）→ 判定為跌倒

## 數據格式

感測器數據窗口格式（50 個時間步 x 6 軸，展平為 300 維向量）：

```
[ax_0, ay_0, az_0, gx_0, gy_0, gz_0,   // 第 1 個時間步（最舊）
 ax_1, ay_1, az_1, gx_1, gy_1, gz_1,   // 第 2 個時間步
 ...
 ax_49, ay_49, az_49, gx_49, gy_49, gz_49]  // 第 50 個時間步（最新）
```

- `ax, ay, az`：加速度計 (m/s²)
- `gx, gy, gz`：陀螺儀 (度/秒)
- 取樣率：50 Hz（每秒 50 個樣本，窗口 = 1 秒）

## 注意事項

- 訓練資料由 `train_fall_detection.py` 的 `generate_normal_activity()`、`generate_fall_data()` 產生（模擬的日常活動與跌倒波形）
- 若修改 `WINDOW_SIZE`、`NUM_AXES` 或取樣率，必須同步修改 ESP32 `config.h` 的 `TFLITE_WINDOW_SIZE`、`TFLITE_NUM_AXES`、`IMU_SAMPLE_RATE_HZ`（韌體編譯時會以 `static_assert` 檢查窗口設定是否一致）
- 韌體在加速度或角速度超過閾值後，會再收集約 0.5 秒資料才推論，讓衝擊落在窗口中段，與訓練資料分布一致
