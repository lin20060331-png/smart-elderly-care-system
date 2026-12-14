"""
智慧長者照護系統 - 跌倒偵測 AI 模型訓練腳本

功能：
  1. 生成合成訓練資料（加速度計 + 陀螺儀）
  2. 建構輕量級神經網路（適用 TFLite / ESP32）
  3. 訓練模型
  4. 轉換為 TFLite 格式（float32，TFLite Micro 可直接執行）
  5. 匯出 C 陣列標頭檔（含模型與標準化參數）供 ESP32 嵌入

輸入：50 個樣本（50 Hz，即 1 秒）的 6 軸數據窗口 (ax, ay, az, gx, gy, gz) = 300 特徵
      加速度單位 m/s²、角速度單位 度/秒，並經 Z-score 標準化
輸出：跌倒機率 (0-1)

輸出檔案流程：
  fall_detection_model.keras → fall_detection.tflite + scaler_params.npz
  → convert_to_header.py → esp32/smart_care_system/fall_detection_model.h
"""

import numpy as np
import tensorflow as tf
from tensorflow import keras
from sklearn.model_selection import train_test_split
from sklearn.preprocessing import StandardScaler
import os

# 同目錄的標頭檔轉換工具（確保陣列名稱與 ESP32 韌體一致）
from convert_to_header import convert_tflite_to_header

# ===== 設定隨機種子以確保可重現性 =====
SEED = 42
np.random.seed(SEED)
tf.random.set_seed(SEED)

# ===== 超參數設定 =====
SAMPLE_RATE_HZ = 50       # 取樣率（需與 ESP32 config.h 的 IMU_SAMPLE_RATE_HZ 一致）
WINDOW_SIZE = 50          # 每個樣本的時間窗口大小（需與 TFLITE_WINDOW_SIZE 一致）
NUM_AXES = 6              # 6 軸數據 (ax, ay, az, gx, gy, gz)
NUM_FEATURES = WINDOW_SIZE * NUM_AXES  # 300 個特徵
NUM_SAMPLES = 10000       # 合成樣本總數
FALL_RATIO = 0.3          # 跌倒樣本佔比
EPOCHS = 50               # 訓練回合數
BATCH_SIZE = 64           # 批次大小
LEARNING_RATE = 0.001     # 學習率

# 輸出路徑
OUTPUT_DIR = os.path.dirname(os.path.abspath(__file__))
# Keras 3（TensorFlow 2.16 起）要求 model.save() 的檔名必須以 .keras 結尾
MODEL_PATH = os.path.join(OUTPUT_DIR, "fall_detection_model.keras")
TFLITE_PATH = os.path.join(OUTPUT_DIR, "fall_detection.tflite")
SCALER_PATH = os.path.join(OUTPUT_DIR, "scaler_params.npz")
# C 標頭檔直接輸出到 ESP32 Arduino 專案資料夾（fall_detection.cpp 以此檔名引用）
HEADER_PATH = os.path.normpath(
    os.path.join(OUTPUT_DIR, "..", "esp32", "smart_care_system", "fall_detection_model.h")
)


# ==========================================================
# 第一部分：合成訓練資料生成
# ==========================================================

def generate_normal_activity(num_samples):
    """
    生成正常活動的模擬感測器數據
    包含：靜止、行走、緩慢坐下、站立等日常動作

    正常活動特徵：
    - 加速度變化平緩，主要受重力影響 (az ≈ 9.8 m/s²)
    - 陀螺儀數值較小且穩定
    """
    data = []

    for _ in range(num_samples):
        # 隨機選擇一種正常活動模式
        activity = np.random.choice(["stationary", "walking", "sitting", "standing"])

        if activity == "stationary":
            # 靜止狀態：微小的隨機噪聲
            ax = np.random.normal(0.0, 0.1, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.1, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.1, WINDOW_SIZE)
            gx = np.random.normal(0.0, 2.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 2.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        elif activity == "walking":
            # 行走：週期性的加速度變化
            t = np.linspace(0, 2 * np.pi * 3, WINDOW_SIZE)  # 約 3 步
            step_freq = np.random.uniform(1.5, 2.5)
            ax = np.random.normal(0.0, 0.3, WINDOW_SIZE) + 0.5 * np.sin(step_freq * t)
            ay = np.random.normal(0.0, 0.3, WINDOW_SIZE) + 0.3 * np.sin(step_freq * t + np.pi / 4)
            az = np.random.normal(9.8, 0.3, WINDOW_SIZE) + 0.8 * np.sin(2 * step_freq * t)
            gx = np.random.normal(0.0, 5.0, WINDOW_SIZE) + 10 * np.sin(step_freq * t)
            gy = np.random.normal(0.0, 5.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 3.0, WINDOW_SIZE)

        elif activity == "sitting":
            # 緩慢坐下：平緩的加速度變化
            transition_start = np.random.randint(10, 30)
            transition_len = np.random.randint(8, 15)
            ax = np.random.normal(0.0, 0.15, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.15, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.15, WINDOW_SIZE)
            # 坐下時 Z 軸有短暫降低
            az[transition_start:transition_start + transition_len] -= np.linspace(0, 1.5, transition_len)
            gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        else:  # standing
            # 站立：與靜止類似但有微小晃動
            ax = np.random.normal(0.0, 0.2, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.2, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.2, WINDOW_SIZE)
            gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        # 組合 6 軸數據並展平為一維向量
        sample = np.column_stack([ax, ay, az, gx, gy, gz]).flatten()
        data.append(sample)

    return np.array(data)


def generate_fall_data(num_samples):
    """
    生成跌倒事件的模擬感測器數據

    跌倒特徵：
    - 自由落體階段：加速度合成值接近 0（失重）
    - 衝擊階段：加速度合成值急劇增大（> 3g）
    - 靜止階段：跌倒後身體姿態改變，加速度方向改變
    - 陀螺儀角速度急劇變化
    """
    data = []

    for _ in range(num_samples):
        # 隨機決定跌倒發生的時間點
        fall_start = np.random.randint(10, 30)
        # 自由落體持續時間（5-11 個樣本，以 50Hz 取樣率計算約 0.1-0.22 秒）
        freefall_len = np.random.randint(5, 12)
        # 衝擊持續時間
        impact_len = np.random.randint(3, 8)
        impact_start = fall_start + freefall_len

        # 初始化為正常站立數據
        ax = np.random.normal(0.0, 0.2, WINDOW_SIZE)
        ay = np.random.normal(0.0, 0.2, WINDOW_SIZE)
        az = np.random.normal(9.8, 0.2, WINDOW_SIZE)
        gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
        gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
        gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        # 自由落體階段：加速度趨近零
        if fall_start + freefall_len <= WINDOW_SIZE:
            az[fall_start:fall_start + freefall_len] = np.random.normal(0.5, 0.3, freefall_len)
            ax[fall_start:fall_start + freefall_len] = np.random.normal(0.0, 0.5, freefall_len)
            ay[fall_start:fall_start + freefall_len] = np.random.normal(0.0, 0.5, freefall_len)
            # 自由落體時角速度增大
            gx[fall_start:fall_start + freefall_len] = np.random.normal(0, 50, freefall_len)
            gy[fall_start:fall_start + freefall_len] = np.random.normal(0, 50, freefall_len)

        # 衝擊階段：加速度急劇增大
        if impact_start + impact_len <= WINDOW_SIZE:
            impact_magnitude = np.random.uniform(25, 60)  # 高加速度衝擊
            az[impact_start:impact_start + impact_len] = np.random.normal(
                impact_magnitude, 5, impact_len
            )
            ax[impact_start:impact_start + impact_len] = np.random.normal(
                np.random.uniform(-15, 15), 3, impact_len
            )
            ay[impact_start:impact_start + impact_len] = np.random.normal(
                np.random.uniform(-15, 15), 3, impact_len
            )
            # 衝擊時的角速度峰值
            gx[impact_start:impact_start + impact_len] = np.random.normal(0, 100, impact_len)
            gy[impact_start:impact_start + impact_len] = np.random.normal(0, 100, impact_len)
            gz[impact_start:impact_start + impact_len] = np.random.normal(0, 80, impact_len)

        # 跌倒後靜止階段：身體姿態改變（加速度方向不同於站立）
        post_fall = impact_start + impact_len
        if post_fall < WINDOW_SIZE:
            # 跌倒後可能側躺或仰臥，重力分布在不同軸
            fall_orientation = np.random.choice(["side", "back", "face"])
            remaining = WINDOW_SIZE - post_fall
            if fall_orientation == "side":
                ax[post_fall:] = np.random.normal(9.5, 0.3, remaining)
                ay[post_fall:] = np.random.normal(0.0, 0.3, remaining)
                az[post_fall:] = np.random.normal(0.5, 0.3, remaining)
            elif fall_orientation == "back":
                ax[post_fall:] = np.random.normal(0.0, 0.3, remaining)
                ay[post_fall:] = np.random.normal(9.5, 0.3, remaining)
                az[post_fall:] = np.random.normal(0.5, 0.3, remaining)
            else:
                ax[post_fall:] = np.random.normal(0.0, 0.3, remaining)
                ay[post_fall:] = np.random.normal(-9.5, 0.3, remaining)
                az[post_fall:] = np.random.normal(0.5, 0.3, remaining)
            # 跌倒後角速度恢復平穩
            gx[post_fall:] = np.random.normal(0, 2.0, remaining)
            gy[post_fall:] = np.random.normal(0, 2.0, remaining)
            gz[post_fall:] = np.random.normal(0, 2.0, remaining)

        sample = np.column_stack([ax, ay, az, gx, gy, gz]).flatten()
        data.append(sample)

    return np.array(data)


def generate_dataset():
    """
    生成完整的訓練數據集

    返回：
      X: 特徵矩陣 (num_samples, 300)
      y: 標籤向量 (num_samples,)，0=正常，1=跌倒
    """
    num_fall = int(NUM_SAMPLES * FALL_RATIO)
    num_normal = NUM_SAMPLES - num_fall

    print(f"生成合成數據集...")
    print(f"  正常活動樣本數：{num_normal}")
    print(f"  跌倒事件樣本數：{num_fall}")

    normal_data = generate_normal_activity(num_normal)
    fall_data = generate_fall_data(num_fall)

    X = np.vstack([normal_data, fall_data])
    y = np.concatenate([np.zeros(num_normal), np.ones(num_fall)])

    # 隨機打亂數據順序
    shuffle_idx = np.random.permutation(len(X))
    X = X[shuffle_idx]
    y = y[shuffle_idx]

    print(f"  數據集形狀：X={X.shape}, y={y.shape}")
    return X, y


# ==========================================================
# 第二部分：數據預處理
# ==========================================================

def preprocess_data(X_train, X_test):
    """
    數據標準化（Z-score 正規化）
    將每個特徵縮放到均值=0、標準差=1

    同時儲存縮放參數，供推論時使用
    """
    scaler = StandardScaler()
    X_train_scaled = scaler.fit_transform(X_train)
    X_test_scaled = scaler.transform(X_test)

    # 儲存縮放參數供 ESP32 端使用（convert_to_header.py 會匯出到 C 標頭檔）
    np.savez(
        SCALER_PATH,
        mean=scaler.mean_.astype(np.float32),
        scale=scaler.scale_.astype(np.float32),
        window_size=np.int32(WINDOW_SIZE),
        num_axes=np.int32(NUM_AXES),
    )
    print(f"縮放參數已儲存至：{SCALER_PATH}")

    return X_train_scaled, X_test_scaled, scaler


# ==========================================================
# 第三部分：模型建構
# ==========================================================

def build_model():
    """
    建構輕量級全連接神經網路

    架構設計考量：
    - 模型大小 < 50KB（適用 ESP32 的有限記憶體）
    - 使用較少的參數但保持足夠的表達能力
    - 使用 Dropout 防止過擬合
    """
    model = keras.Sequential([
        # 輸入層：300 個特徵（50 樣本 x 6 軸）
        keras.layers.Input(shape=(NUM_FEATURES,), name="sensor_input"),

        # 第一隱藏層：壓縮特徵
        keras.layers.Dense(64, activation="relu", name="dense_1"),
        keras.layers.BatchNormalization(name="bn_1"),
        keras.layers.Dropout(0.3, name="dropout_1"),

        # 第二隱藏層：進一步提取模式
        keras.layers.Dense(32, activation="relu", name="dense_2"),
        keras.layers.BatchNormalization(name="bn_2"),
        keras.layers.Dropout(0.2, name="dropout_2"),

        # 第三隱藏層
        keras.layers.Dense(16, activation="relu", name="dense_3"),

        # 輸出層：跌倒機率（0-1）
        keras.layers.Dense(1, activation="sigmoid", name="fall_probability"),
    ], name="fall_detection_model")

    model.compile(
        optimizer=keras.optimizers.Adam(learning_rate=LEARNING_RATE),
        loss="binary_crossentropy",
        metrics=["accuracy", keras.metrics.AUC(name="auc")],
    )

    model.summary()
    return model


# ==========================================================
# 第四部分：模型訓練
# ==========================================================

def train_model(model, X_train, y_train, X_val, y_val):
    """
    訓練模型並使用早停策略防止過擬合
    """
    callbacks = [
        # 早停：驗證集 AUC 連續 8 個 epoch 無改善則停止
        keras.callbacks.EarlyStopping(
            monitor="val_auc",
            patience=8,
            mode="max",
            restore_best_weights=True,
            verbose=1,
        ),
        # 降低學習率：驗證損失停滯時自動降低
        keras.callbacks.ReduceLROnPlateau(
            monitor="val_loss",
            factor=0.5,
            patience=4,
            min_lr=1e-6,
            verbose=1,
        ),
    ]

    print("\n開始訓練模型...")
    history = model.fit(
        X_train, y_train,
        validation_data=(X_val, y_val),
        epochs=EPOCHS,
        batch_size=BATCH_SIZE,
        callbacks=callbacks,
        verbose=1,
    )

    return history


# ==========================================================
# 第五部分：模型評估
# ==========================================================

def evaluate_model(model, X_test, y_test):
    """
    評估模型在測試集上的表現
    """
    print("\n===== 模型評估 =====")
    # return_dict=True：Keras 3 的 metrics_names 不再逐一列出指標，改用字典較穩定
    results = model.evaluate(X_test, y_test, verbose=0, return_dict=True)

    for name, value in results.items():
        print(f"  {name}: {float(value):.4f}")

    # 計算混淆矩陣
    y_pred = (model.predict(X_test, verbose=0) > 0.5).astype(int).flatten()
    tp = np.sum((y_pred == 1) & (y_test == 1))
    tn = np.sum((y_pred == 0) & (y_test == 0))
    fp = np.sum((y_pred == 1) & (y_test == 0))
    fn = np.sum((y_pred == 0) & (y_test == 1))

    precision = tp / (tp + fp) if (tp + fp) > 0 else 0
    recall = tp / (tp + fn) if (tp + fn) > 0 else 0
    f1 = 2 * precision * recall / (precision + recall) if (precision + recall) > 0 else 0

    print(f"\n  混淆矩陣：")
    print(f"    真陽性 (TP): {tp}")
    print(f"    真陰性 (TN): {tn}")
    print(f"    假陽性 (FP): {fp}")
    print(f"    假陰性 (FN): {fn}")
    print(f"  精確率 (Precision): {precision:.4f}")
    print(f"  召回率 (Recall):    {recall:.4f}")
    print(f"  F1 分數:            {f1:.4f}")

    return results


# ==========================================================
# 第六部分：TFLite 轉換
# ==========================================================

def convert_to_tflite(model):
    """
    將 Keras 模型轉換為 TFLite 格式

    使用純 float32 模型（不做量化）：
    - TFLite Micro 不支援 float16 量化與「動態範圍（hybrid）量化」的運算子
    - float32 模型約 90 KB，放在 ESP32 Flash 中綽綽有餘，推論 tensor arena 約數 KB
    - ESP32 端輸入/輸出皆為 float32，不需要額外的量化參數
    """
    print("\n===== 轉換為 TFLite =====")

    # 儲存 Keras 模型（Keras 3 需使用 .keras 副檔名）
    model.save(MODEL_PATH)
    print(f"Keras 模型已儲存至：{MODEL_PATH}")

    # 直接由記憶體中的 Keras 模型轉換（不經 SavedModel 目錄）
    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    # 僅使用 TFLite 內建運算子，確保 TFLite Micro 相容
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS]
    tflite_model = converter.convert()

    # 儲存 TFLite 模型
    with open(TFLITE_PATH, "wb") as f:
        f.write(tflite_model)

    model_size_kb = len(tflite_model) / 1024
    print(f"TFLite 模型已儲存至：{TFLITE_PATH}")
    print(f"模型大小：{model_size_kb:.1f} KB")

    if model_size_kb > 200:
        print("⚠️  警告：模型超過 200KB，請確認 ESP32 Flash 分割區空間足夠")
    else:
        print("✓ 模型大小符合 ESP32 部署要求（< 200KB）")

    return tflite_model


def verify_tflite_model(tflite_model, model, X_sample):
    """
    驗證 TFLite 模型是否能正確推論，並與 Keras 模型輸出比對
    """
    print("\n驗證 TFLite 模型推論...")
    interpreter = tf.lite.Interpreter(model_content=tflite_model)
    interpreter.allocate_tensors()

    input_details = interpreter.get_input_details()
    output_details = interpreter.get_output_details()

    print(f"  輸入形狀：{input_details[0]['shape']}")
    print(f"  輸入型別：{input_details[0]['dtype']}")
    print(f"  輸出形狀：{output_details[0]['shape']}")
    print(f"  輸出型別：{output_details[0]['dtype']}")

    # ESP32 端以 float32 餵入資料，確認轉換後仍為 float32
    if input_details[0]["dtype"] != np.float32 or output_details[0]["dtype"] != np.float32:
        raise RuntimeError("TFLite 模型輸入/輸出必須為 float32，請檢查轉換設定")

    # 使用（已標準化的）測試資料比對 Keras 與 TFLite 的輸出
    max_diff = 0.0
    for i in range(min(20, len(X_sample))):
        test_input = X_sample[i : i + 1].astype(np.float32)
        interpreter.set_tensor(input_details[0]["index"], test_input)
        interpreter.invoke()
        tflite_out = float(interpreter.get_tensor(output_details[0]["index"])[0][0])
        keras_out = float(model.predict(test_input, verbose=0)[0][0])
        max_diff = max(max_diff, abs(tflite_out - keras_out))

    print(f"  Keras 與 TFLite 輸出最大差異：{max_diff:.6f}")
    if max_diff > 1e-3:
        print("  ⚠️  警告：TFLite 輸出與 Keras 差異偏大")
    else:
        print("  ✓ TFLite 模型推論驗證通過")


# ==========================================================
# 第七部分：匯出 C 標頭檔
# ==========================================================

def export_c_header():
    """
    呼叫 convert_to_header.py，將 TFLite 模型與標準化參數（mean/std）
    匯出為 ESP32 專案中的 fall_detection_model.h
    """
    print("\n===== 匯出 C 標頭檔 =====")
    convert_tflite_to_header(TFLITE_PATH, HEADER_PATH, SCALER_PATH)


# ==========================================================
# 主程式
# ==========================================================

def main():
    print("=" * 60)
    print("  智慧長者照護系統 - 跌倒偵測模型訓練")
    print("=" * 60)

    # 步驟 1：生成合成數據
    X, y = generate_dataset()

    # 步驟 2：切分訓練集 / 驗證集 / 測試集（70% / 15% / 15%）
    X_train_val, X_test, y_train_val, y_test = train_test_split(
        X, y, test_size=0.15, random_state=SEED, stratify=y
    )
    X_train, X_val, y_train, y_val = train_test_split(
        X_train_val, y_train_val, test_size=0.176, random_state=SEED, stratify=y_train_val
    )
    # 0.176 * 0.85 ≈ 0.15 → 最終比例約 70/15/15

    print(f"\n數據集切分：")
    print(f"  訓練集：{X_train.shape[0]} 筆 (跌倒 {int(y_train.sum())} 筆)")
    print(f"  驗證集：{X_val.shape[0]} 筆 (跌倒 {int(y_val.sum())} 筆)")
    print(f"  測試集：{X_test.shape[0]} 筆 (跌倒 {int(y_test.sum())} 筆)")

    # 步驟 3：數據預處理（標準化）
    X_train, X_test, scaler = preprocess_data(X_train, X_test)
    X_val = scaler.transform(X_val)

    # 步驟 4：建構模型
    model = build_model()

    # 步驟 5：訓練模型
    history = train_model(model, X_train, y_train, X_val, y_val)

    # 步驟 6：評估模型
    evaluate_model(model, X_test, y_test)

    # 步驟 7：轉換為 TFLite 並驗證
    tflite_model = convert_to_tflite(model)
    verify_tflite_model(tflite_model, model, X_test)

    # 步驟 8：匯出 C 標頭檔（模型 + 標準化參數）
    export_c_header()

    print("\n" + "=" * 60)
    print("  訓練完成！輸出檔案：")
    print(f"    Keras 模型：{MODEL_PATH}")
    print(f"    TFLite 模型：{TFLITE_PATH}")
    print(f"    C 標頭檔：{HEADER_PATH}")
    print(f"    縮放參數：{SCALER_PATH}")
    print("=" * 60)


if __name__ == "__main__":
    main()
