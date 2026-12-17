"""
跌倒偵測模型訓練

用模擬的 6 軸 IMU 資料訓練一個小型全連接網路，轉成 float32 TFLite，
最後輸出 ESP32 用的標頭檔 esp32/smart_care_system/fall_detection_model.h。

輸入：50 Hz、1 秒的窗口，(ax, ay, az, gx, gy, gz) x 50 = 300 個特徵
      加速度 m/s²、角速度 度/秒，經 Z-score 標準化
輸出：跌倒機率 0~1
"""

import numpy as np
import tensorflow as tf
from tensorflow import keras
from sklearn.model_selection import train_test_split
from sklearn.preprocessing import StandardScaler
import os

# 用同一支轉換程式，陣列名稱才會跟韌體對得上
from convert_to_header import convert_tflite_to_header

SEED = 42
np.random.seed(SEED)
tf.random.set_seed(SEED)

SAMPLE_RATE_HZ = 50       # 要跟 config.h 的 IMU_SAMPLE_RATE_HZ 一樣
WINDOW_SIZE = 50          # 要跟 TFLITE_WINDOW_SIZE 一樣
NUM_AXES = 6
NUM_FEATURES = WINDOW_SIZE * NUM_AXES  # 300
NUM_SAMPLES = 10000
FALL_RATIO = 0.3
EPOCHS = 50
BATCH_SIZE = 64
LEARNING_RATE = 0.001

OUTPUT_DIR = os.path.dirname(os.path.abspath(__file__))
# Keras 3（TF 2.16 之後）model.save() 檔名一定要 .keras 結尾
MODEL_PATH = os.path.join(OUTPUT_DIR, "fall_detection_model.keras")
TFLITE_PATH = os.path.join(OUTPUT_DIR, "fall_detection.tflite")
SCALER_PATH = os.path.join(OUTPUT_DIR, "scaler_params.npz")
# 直接輸出到 ESP32 專案資料夾，fall_detection.cpp 用這個檔名 include
HEADER_PATH = os.path.normpath(
    os.path.join(OUTPUT_DIR, "..", "esp32", "smart_care_system", "fall_detection_model.h")
)


# ---- 模擬資料 ----

def generate_normal_activity(num_samples):
    """日常動作：靜止、走路、慢慢坐下、站著。重力主要在 az（約 9.8）。"""
    data = []

    for _ in range(num_samples):
        activity = np.random.choice(["stationary", "walking", "sitting", "standing"])

        if activity == "stationary":
            ax = np.random.normal(0.0, 0.1, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.1, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.1, WINDOW_SIZE)
            gx = np.random.normal(0.0, 2.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 2.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        elif activity == "walking":
            t = np.linspace(0, 2 * np.pi * 3, WINDOW_SIZE)  # 大約 3 步
            step_freq = np.random.uniform(1.5, 2.5)
            ax = np.random.normal(0.0, 0.3, WINDOW_SIZE) + 0.5 * np.sin(step_freq * t)
            ay = np.random.normal(0.0, 0.3, WINDOW_SIZE) + 0.3 * np.sin(step_freq * t + np.pi / 4)
            az = np.random.normal(9.8, 0.3, WINDOW_SIZE) + 0.8 * np.sin(2 * step_freq * t)
            gx = np.random.normal(0.0, 5.0, WINDOW_SIZE) + 10 * np.sin(step_freq * t)
            gy = np.random.normal(0.0, 5.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 3.0, WINDOW_SIZE)

        elif activity == "sitting":
            transition_start = np.random.randint(10, 30)
            transition_len = np.random.randint(8, 15)
            ax = np.random.normal(0.0, 0.15, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.15, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.15, WINDOW_SIZE)
            # 坐下那一段 az 會短暫變小
            az[transition_start:transition_start + transition_len] -= np.linspace(0, 1.5, transition_len)
            gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        else:  # standing，比靜止多一點晃動
            ax = np.random.normal(0.0, 0.2, WINDOW_SIZE)
            ay = np.random.normal(0.0, 0.2, WINDOW_SIZE)
            az = np.random.normal(9.8, 0.2, WINDOW_SIZE)
            gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
            gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        sample = np.column_stack([ax, ay, az, gx, gy, gz]).flatten()
        data.append(sample)

    return np.array(data)


def generate_fall_data(num_samples):
    """
    跌倒分三段：
    失重（加速度接近 0）-> 撞擊（> 3g，角速度很大）-> 躺著不動（重力換到別的軸）
    """
    data = []

    for _ in range(num_samples):
        fall_start = np.random.randint(10, 30)
        # 失重 5~11 個樣本，50 Hz 下大約 0.1~0.22 秒
        freefall_len = np.random.randint(5, 12)
        impact_len = np.random.randint(3, 8)
        impact_start = fall_start + freefall_len

        # 先填一般站立的資料
        ax = np.random.normal(0.0, 0.2, WINDOW_SIZE)
        ay = np.random.normal(0.0, 0.2, WINDOW_SIZE)
        az = np.random.normal(9.8, 0.2, WINDOW_SIZE)
        gx = np.random.normal(0.0, 3.0, WINDOW_SIZE)
        gy = np.random.normal(0.0, 3.0, WINDOW_SIZE)
        gz = np.random.normal(0.0, 2.0, WINDOW_SIZE)

        # 失重
        if fall_start + freefall_len <= WINDOW_SIZE:
            az[fall_start:fall_start + freefall_len] = np.random.normal(0.5, 0.3, freefall_len)
            ax[fall_start:fall_start + freefall_len] = np.random.normal(0.0, 0.5, freefall_len)
            ay[fall_start:fall_start + freefall_len] = np.random.normal(0.0, 0.5, freefall_len)
            gx[fall_start:fall_start + freefall_len] = np.random.normal(0, 50, freefall_len)
            gy[fall_start:fall_start + freefall_len] = np.random.normal(0, 50, freefall_len)

        # 撞擊
        if impact_start + impact_len <= WINDOW_SIZE:
            impact_magnitude = np.random.uniform(25, 60)
            az[impact_start:impact_start + impact_len] = np.random.normal(
                impact_magnitude, 5, impact_len
            )
            ax[impact_start:impact_start + impact_len] = np.random.normal(
                np.random.uniform(-15, 15), 3, impact_len
            )
            ay[impact_start:impact_start + impact_len] = np.random.normal(
                np.random.uniform(-15, 15), 3, impact_len
            )
            gx[impact_start:impact_start + impact_len] = np.random.normal(0, 100, impact_len)
            gy[impact_start:impact_start + impact_len] = np.random.normal(0, 100, impact_len)
            gz[impact_start:impact_start + impact_len] = np.random.normal(0, 80, impact_len)

        # 倒地後：側躺 / 仰躺 / 趴著，重力落在不同軸
        post_fall = impact_start + impact_len
        if post_fall < WINDOW_SIZE:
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
            gx[post_fall:] = np.random.normal(0, 2.0, remaining)
            gy[post_fall:] = np.random.normal(0, 2.0, remaining)
            gz[post_fall:] = np.random.normal(0, 2.0, remaining)

        sample = np.column_stack([ax, ay, az, gx, gy, gz]).flatten()
        data.append(sample)

    return np.array(data)


def generate_dataset():
    """回傳 X (num_samples, 300) 和 y（0=正常，1=跌倒），已打亂順序。"""
    num_fall = int(NUM_SAMPLES * FALL_RATIO)
    num_normal = NUM_SAMPLES - num_fall

    print(f"生成合成數據集...")
    print(f"  正常活動樣本數：{num_normal}")
    print(f"  跌倒事件樣本數：{num_fall}")

    normal_data = generate_normal_activity(num_normal)
    fall_data = generate_fall_data(num_fall)

    X = np.vstack([normal_data, fall_data])
    y = np.concatenate([np.zeros(num_normal), np.ones(num_fall)])

    shuffle_idx = np.random.permutation(len(X))
    X = X[shuffle_idx]
    y = y[shuffle_idx]

    print(f"  數據集形狀：X={X.shape}, y={y.shape}")
    return X, y


# ---- 前處理 ----

def preprocess_data(X_train, X_test):
    """Z-score 標準化，並把 mean / scale 存檔給 ESP32 用。"""
    scaler = StandardScaler()
    X_train_scaled = scaler.fit_transform(X_train)
    X_test_scaled = scaler.transform(X_test)

    # convert_to_header.py 會把這些參數一起寫進標頭檔
    np.savez(
        SCALER_PATH,
        mean=scaler.mean_.astype(np.float32),
        scale=scaler.scale_.astype(np.float32),
        window_size=np.int32(WINDOW_SIZE),
        num_axes=np.int32(NUM_AXES),
    )
    print(f"縮放參數已儲存至：{SCALER_PATH}")

    return X_train_scaled, X_test_scaled, scaler


# ---- 模型 ----

def build_model():
    # 刻意做小，ESP32 記憶體有限
    model = keras.Sequential([
        keras.layers.Input(shape=(NUM_FEATURES,), name="sensor_input"),

        keras.layers.Dense(64, activation="relu", name="dense_1"),
        keras.layers.BatchNormalization(name="bn_1"),
        keras.layers.Dropout(0.3, name="dropout_1"),

        keras.layers.Dense(32, activation="relu", name="dense_2"),
        keras.layers.BatchNormalization(name="bn_2"),
        keras.layers.Dropout(0.2, name="dropout_2"),

        keras.layers.Dense(16, activation="relu", name="dense_3"),

        keras.layers.Dense(1, activation="sigmoid", name="fall_probability"),
    ], name="fall_detection_model")

    model.compile(
        optimizer=keras.optimizers.Adam(learning_rate=LEARNING_RATE),
        loss="binary_crossentropy",
        metrics=["accuracy", keras.metrics.AUC(name="auc")],
    )

    model.summary()
    return model


def train_model(model, X_train, y_train, X_val, y_val):
    callbacks = [
        # val_auc 連續 8 個 epoch 沒進步就停
        keras.callbacks.EarlyStopping(
            monitor="val_auc",
            patience=8,
            mode="max",
            restore_best_weights=True,
            verbose=1,
        ),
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


def evaluate_model(model, X_test, y_test):
    print("\n[模型評估]")
    # Keras 3 的 metrics_names 不會逐一列出指標，用 return_dict 比較保險
    results = model.evaluate(X_test, y_test, verbose=0, return_dict=True)

    for name, value in results.items():
        print(f"  {name}: {float(value):.4f}")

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


# ---- 轉 TFLite ----

def convert_to_tflite(model):
    """
    不做量化，直接輸出 float32：
    TFLite Micro 不支援 float16 和 dynamic range 量化的運算子，
    float32 版大約 90 KB，ESP32 Flash 放得下，輸入輸出也不用另外處理量化參數。
    """
    print("\n[轉換為 TFLite]")

    model.save(MODEL_PATH)
    print(f"Keras 模型已儲存至：{MODEL_PATH}")

    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    # 只用內建運算子，TFLite Micro 才跑得動
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS]
    tflite_model = converter.convert()

    with open(TFLITE_PATH, "wb") as f:
        f.write(tflite_model)

    model_size_kb = len(tflite_model) / 1024
    print(f"TFLite 模型已儲存至：{TFLITE_PATH}")
    print(f"模型大小：{model_size_kb:.1f} KB")

    if model_size_kb > 200:
        print("警告：模型超過 200KB，請確認 ESP32 Flash 分割區空間足夠")
    else:
        print("模型大小 < 200KB，可以放進 ESP32")

    return tflite_model


def verify_tflite_model(tflite_model, model, X_sample):
    """拿測試資料比對 TFLite 和 Keras 的輸出差多少。"""
    print("\n驗證 TFLite 模型推論...")
    interpreter = tf.lite.Interpreter(model_content=tflite_model)
    interpreter.allocate_tensors()

    input_details = interpreter.get_input_details()
    output_details = interpreter.get_output_details()

    print(f"  輸入形狀：{input_details[0]['shape']}")
    print(f"  輸入型別：{input_details[0]['dtype']}")
    print(f"  輸出形狀：{output_details[0]['shape']}")
    print(f"  輸出型別：{output_details[0]['dtype']}")

    # ESP32 端是直接餵 float32
    if input_details[0]["dtype"] != np.float32 or output_details[0]["dtype"] != np.float32:
        raise RuntimeError("TFLite 模型輸入/輸出必須為 float32，請檢查轉換設定")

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
        print("  警告：TFLite 輸出與 Keras 差異偏大")
    else:
        print("  TFLite 推論結果與 Keras 一致")


def export_c_header():
    print("\n[匯出 C 標頭檔]")
    convert_tflite_to_header(TFLITE_PATH, HEADER_PATH, SCALER_PATH)


def main():
    print("跌倒偵測模型訓練")

    X, y = generate_dataset()

    # 切成 train / val / test，0.176 * 0.85 ≈ 0.15，所以大約是 70 / 15 / 15
    X_train_val, X_test, y_train_val, y_test = train_test_split(
        X, y, test_size=0.15, random_state=SEED, stratify=y
    )
    X_train, X_val, y_train, y_val = train_test_split(
        X_train_val, y_train_val, test_size=0.176, random_state=SEED, stratify=y_train_val
    )

    print(f"\n數據集切分：")
    print(f"  訓練集：{X_train.shape[0]} 筆 (跌倒 {int(y_train.sum())} 筆)")
    print(f"  驗證集：{X_val.shape[0]} 筆 (跌倒 {int(y_val.sum())} 筆)")
    print(f"  測試集：{X_test.shape[0]} 筆 (跌倒 {int(y_test.sum())} 筆)")

    X_train, X_test, scaler = preprocess_data(X_train, X_test)
    X_val = scaler.transform(X_val)

    model = build_model()
    history = train_model(model, X_train, y_train, X_val, y_val)
    evaluate_model(model, X_test, y_test)

    tflite_model = convert_to_tflite(model)
    verify_tflite_model(tflite_model, model, X_test)

    export_c_header()

    print("\n訓練完成，輸出檔案：")
    print(f"  Keras 模型：{MODEL_PATH}")
    print(f"  TFLite 模型：{TFLITE_PATH}")
    print(f"  C 標頭檔：{HEADER_PATH}")
    print(f"  縮放參數：{SCALER_PATH}")


if __name__ == "__main__":
    main()
