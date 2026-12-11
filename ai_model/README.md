# 跌倒偵測 AI 模型 - 訓練與部署指南

## 概述

本模型為智慧長者照護系統的跌倒偵測元件，使用 TensorFlow Lite 部署於 ESP32 微控制器。

模型規格：
- 輸入：50 個時間樣本 x 6 軸感測器數據 (ax, ay, az, gx, gy, gz) = 300 個特徵
- 輸出：跌倒機率 (0.0 ~ 1.0)
- 架構：全連接神經網路 (Dense 64 → 32 → 16 → 1)
- 模型大小：< 50KB（適用 ESP32）

## 環境建置

```bash
pip install -r requirements.txt
```

## 訓練模型

```bash
python train_fall_detection.py
```

訓練完成後會產生以下檔案：
| 檔案 | 說明 |
|------|------|
| `fall_detection_model/` | Keras SavedModel 格式 |
| `fall_detection.tflite` | TFLite 量化模型 |
| `fall_detection_model.h` | C 標頭檔（供 ESP32 嵌入） |
| `scaler_params.npz` | 數據標準化參數 |

## 單獨轉換 TFLite 為 C 標頭檔

如果已有 `.tflite` 檔案，可直接轉換：

```bash
python convert_to_header.py fall_detection.tflite output_model.h
```

## ESP32 部署步驟

1. 將 `fall_detection_model.h` 複製到 ESP32 專案的 `src/` 目錄
2. 在韌體中引用模型：

```cpp
#include "fall_detection_model.h"
#include <TensorFlowLite_ESP32.h>

// 載入模型
const tflite::Model* model = tflite::GetModel(fall_detection_model);

// 建立推論器（配置 tensor arena 大小）
constexpr int kTensorArenaSize = 8 * 1024;
uint8_t tensor_arena[kTensorArenaSize];
```

3. 數據前處理（使用 `scaler_params.npz` 中的均值和標準差）：

```cpp
// 從 scaler_params.npz 取得的標準化參數
// mean[] 和 scale[] 陣列需要手動轉錄到韌體中
float normalized = (raw_value - mean[i]) / scale[i];
```

4. 推論結果判讀：
   - 輸出值 > 0.5 → 判定為跌倒
   - 建議實務閾值：0.7（降低誤報率）

## 數據格式

感測器數據窗口格式（50 個時間步 x 6 軸，展平為 300 維向量）：

```
[ax_0, ay_0, az_0, gx_0, gy_0, gz_0,   // 第 1 個時間步
 ax_1, ay_1, az_1, gx_1, gy_1, gz_1,   // 第 2 個時間步
 ...
 ax_49, ay_49, az_49, gx_49, gy_49, gz_49]  // 第 50 個時間步
```

- `ax, ay, az`：加速度計 (m/s^2)
- `gx, gy, gz`：陀螺儀 (deg/s)
- 取樣率：50 Hz（每秒 50 個樣本，窗口 = 1 秒）

## 注意事項

- 本模型使用合成數據訓練，實際部署前建議使用真實跌倒數據進行微調
- ESP32 記憶體有限，推論時需注意 tensor arena 大小配置
- 建議在 ESP32 端實作滑動窗口機制，每 0.5 秒進行一次推論
