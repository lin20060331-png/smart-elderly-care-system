"""
跌倒偵測模型訓練（SisFall 公開資料集）

用 SisFall 的真人 6 軸 IMU 資料訓練一個小型全連接網路，轉成 float32 TFLite，
最後輸出 ESP32 用的標頭檔 esp32/smart_care_system/fall_detection_model.h。

輸入：50 Hz、1 秒的窗口，(ax, ay, az, gx, gy, gz) x 50 = 300 個特徵
      加速度 m/s²、角速度 度/秒，經 Z-score 標準化
輸出：跌倒機率 0~1

用法：
  python train_fall_detection.py --data <SisFall 資料夾>
  （或設定環境變數 SISFALL_DIR）

訓練集與測試集依「受試者」切分，測試集的人完全沒出現在訓練資料裡。
"""

import argparse
import json
import os

import numpy as np
import tensorflow as tf
from tensorflow import keras
from sklearn.model_selection import GroupShuffleSplit
from sklearn.preprocessing import StandardScaler

# 用同一支轉換程式，陣列名稱才會跟韌體對得上
from convert_to_header import convert_tflite_to_header
from sisfall_dataset import build_dataset, WINDOW_SIZE

SEED = 42
np.random.seed(SEED)
tf.random.set_seed(SEED)

SAMPLE_RATE_HZ = 50       # 要跟 config.h 的 IMU_SAMPLE_RATE_HZ 一樣
NUM_AXES = 6
NUM_FEATURES = WINDOW_SIZE * NUM_AXES  # 300
CONFIDENCE_THRESHOLD = 0.7  # 要跟 config.h 的 TFLITE_CONFIDENCE_THRESHOLD 一樣
TEST_SUBJECT_RATIO = 0.2
VAL_SUBJECT_RATIO = 0.15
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
METRICS_PATH = os.path.join(OUTPUT_DIR, "metrics.json")


def split_by_subject(groups):
    """依受試者切 train / val / test，回傳三組索引。"""
    idx = np.arange(len(groups))
    outer = GroupShuffleSplit(n_splits=1, test_size=TEST_SUBJECT_RATIO, random_state=SEED)
    train_val, test = next(outer.split(idx, groups=groups))
    inner = GroupShuffleSplit(n_splits=1, test_size=VAL_SUBJECT_RATIO, random_state=SEED)
    tr, va = next(inner.split(train_val, groups=groups[train_val]))
    return train_val[tr], train_val[va], test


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


def train_model(model, X_train, y_train, X_val, y_val, class_weight=None):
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
        class_weight=class_weight,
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


def evaluate_system(probs, test_idx, ds):
    """
    以「一次試驗（一個 SisFall 檔）」為單位，模擬整個裝置的行為：
      - 跌倒試驗：有觸發且模型信心 >= 門檻 → 偵測成功
      - 日常動作試驗：任何一次觸發的信心 >= 門檻 → 誤報
    同時列出「只用閾值、不用模型」的誤報率當對照。
    """
    test_subjects = set(ds["groups"][test_idx])
    trial_max = {}
    for p, t in zip(probs, ds["trial"][test_idx]):
        trial_max[t] = max(trial_max.get(t, 0.0), float(p))

    fall_trials = [t for t, (s, _, f) in enumerate(ds["trials"]) if f and s in test_subjects]
    adl_trials = [t for t, (s, _, f) in enumerate(ds["trials"]) if not f and s in test_subjects]

    fall_triggered = sum(1 for t in fall_trials if t in trial_max)
    fall_detected = sum(1 for t in fall_trials if trial_max.get(t, 0.0) >= CONFIDENCE_THRESHOLD)
    adl_triggered = sum(1 for t in adl_trials if t in trial_max)
    adl_false_alarm = sum(1 for t in adl_trials if trial_max.get(t, 0.0) >= CONFIDENCE_THRESHOLD)

    result = {
        "test_subjects": sorted(test_subjects),
        "fall_trials": len(fall_trials),
        "fall_triggered": fall_triggered,
        "fall_detected": fall_detected,
        "sensitivity": fall_detected / max(1, len(fall_trials)),
        "adl_trials": len(adl_trials),
        "adl_false_alarms": adl_false_alarm,
        "false_alarm_rate": adl_false_alarm / max(1, len(adl_trials)),
        "threshold_only_false_alarm_rate": adl_triggered / max(1, len(adl_trials)),
    }

    print("\n[系統層級評估（測試受試者，信心門檻 %.1f）]" % CONFIDENCE_THRESHOLD)
    print(f"  測試受試者：{', '.join(result['test_subjects'])}")
    print(f"  跌倒偵測率：{fall_detected}/{len(fall_trials)} = {result['sensitivity']:.1%}"
          f"（其中 {len(fall_trials) - fall_triggered} 次未達觸發閾值）")
    print(f"  日常動作誤報：{adl_false_alarm}/{len(adl_trials)} = {result['false_alarm_rate']:.1%}")
    print(f"  對照：只用閾值的誤報率 {result['threshold_only_false_alarm_rate']:.1%}")
    return result


def main():
    parser = argparse.ArgumentParser(description="用 SisFall 訓練跌倒偵測模型")
    parser.add_argument("--data", default=os.environ.get("SISFALL_DIR"),
                        help="SisFall 資料夾（含 SA01、SE01… 子資料夾）")
    args = parser.parse_args()
    if not args.data:
        parser.error("請用 --data 或環境變數 SISFALL_DIR 指定 SisFall 資料夾")

    print("跌倒偵測模型訓練（SisFall）")
    print(f"讀取資料：{args.data}")
    ds = build_dataset(args.data)
    X, y, groups = ds["X"], ds["y"], ds["groups"]
    print(f"  試驗數：{len(ds['trials'])}，觸發窗口：{len(X)}（跌倒 {int(y.sum())}）")

    train_idx, val_idx, test_idx = split_by_subject(groups)
    X_train, y_train = X[train_idx], y[train_idx]
    X_val, y_val = X[val_idx], y[val_idx]
    X_test, y_test = X[test_idx], y[test_idx]

    print(f"\n數據集切分（依受試者）：")
    for name, ids, yy in (("訓練集", train_idx, y_train), ("驗證集", val_idx, y_val),
                          ("測試集", test_idx, y_test)):
        print(f"  {name}：{len(ids)} 筆 (跌倒 {int(yy.sum())} 筆，"
              f"{len(set(groups[ids]))} 位受試者)")

    X_train, X_test, scaler = preprocess_data(X_train, X_test)
    X_val = scaler.transform(X_val)

    # 跌倒窗口比日常動作少，用 class weight 平衡
    pos = max(1.0, float(y_train.sum()))
    neg = max(1.0, float(len(y_train) - y_train.sum()))
    class_weight = {0: 1.0, 1: neg / pos}

    model = build_model()
    train_model(model, X_train, y_train, X_val, y_val, class_weight)
    window_metrics = evaluate_model(model, X_test, y_test)

    probs = model.predict(X_test, verbose=0).flatten()
    system_metrics = evaluate_system(probs, test_idx, ds)

    with open(METRICS_PATH, "w", encoding="utf-8") as f:
        json.dump({
            "dataset": "SisFall (Sucerquia et al., 2017)",
            "split": "by subject",
            "confidence_threshold": CONFIDENCE_THRESHOLD,
            "window_metrics": {k: float(v) for k, v in window_metrics.items()},
            "system_metrics": system_metrics,
        }, f, ensure_ascii=False, indent=2)
    print(f"評估結果已儲存至：{METRICS_PATH}")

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
