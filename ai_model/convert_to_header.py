"""
TFLite 模型轉換工具 - 將 .tflite 檔案與標準化參數轉換為 C 語言標頭檔

用途：供 ESP32 等嵌入式系統直接將模型編譯進韌體

使用方式（於 ai_model/ 目錄下執行，全部參數皆可省略）：
    python convert_to_header.py
    python convert_to_header.py fall_detection.tflite ../esp32/smart_care_system/fall_detection_model.h
    python convert_to_header.py fall_detection.tflite out.h --scaler scaler_params.npz

參數：
    input_path   - 輸入的 .tflite 模型檔案（預設：ai_model/fall_detection.tflite）
    output_path  - 輸出的 .h 標頭檔（預設：esp32/smart_care_system/fall_detection_model.h）
    --scaler     - StandardScaler 參數檔（預設：ai_model/scaler_params.npz）

產生的標頭檔內容（名稱固定，ESP32 端 fall_detection.cpp 依此名稱引用）：
    FALL_MODEL_WINDOW_SIZE / FALL_MODEL_NUM_AXES / FALL_MODEL_INPUT_SIZE  巨集
    const unsigned char fall_detection_model[]         TFLite 模型（float32）
    const unsigned int  fall_detection_model_len       模型位元組數
    const float fall_detection_scaler_mean[]           每個特徵的平均值（Z-score）
    const float fall_detection_scaler_std[]            每個特徵的標準差（Z-score）
"""

import argparse
import datetime
import os
import sys

import numpy as np

# ===== 預設路徑（與 train_fall_detection.py 一致） =====
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_TFLITE_PATH = os.path.join(SCRIPT_DIR, "fall_detection.tflite")
DEFAULT_SCALER_PATH = os.path.join(SCRIPT_DIR, "scaler_params.npz")
DEFAULT_HEADER_PATH = os.path.normpath(
    os.path.join(SCRIPT_DIR, "..", "esp32", "smart_care_system", "fall_detection_model.h")
)

# ===== 固定的 C 名稱（ESP32 韌體依賴這些名稱，請勿任意修改） =====
MODEL_VAR = "fall_detection_model"
MEAN_VAR = "fall_detection_scaler_mean"
STD_VAR = "fall_detection_scaler_std"
GUARD_NAME = "FALL_DETECTION_MODEL_H"

# 預設窗口設定（舊版 scaler_params.npz 未儲存時使用）
DEFAULT_WINDOW_SIZE = 50
DEFAULT_NUM_AXES = 6


def _format_float_array(values, per_line=6):
    """將浮點數陣列格式化為 C 初始值（每行 per_line 個）"""
    lines = []
    for i in range(0, len(values), per_line):
        chunk = values[i : i + per_line]
        text = ", ".join(f"{float(v):.9g}f" for v in chunk)
        trailing = "," if i + per_line < len(values) else ""
        lines.append(f"    {text}{trailing}")
    return lines


def load_scaler(scaler_path):
    """讀取 StandardScaler 參數，回傳 (mean, std, window_size, num_axes)"""
    if not os.path.exists(scaler_path):
        print(f"錯誤：找不到標準化參數檔 '{scaler_path}'（請先執行 train_fall_detection.py）")
        sys.exit(1)

    params = np.load(scaler_path)
    mean = params["mean"].astype(np.float32).flatten()
    std = params["scale"].astype(np.float32).flatten()
    window_size = int(params["window_size"]) if "window_size" in params else DEFAULT_WINDOW_SIZE
    num_axes = int(params["num_axes"]) if "num_axes" in params else DEFAULT_NUM_AXES

    expected = window_size * num_axes
    if mean.size != expected or std.size != expected:
        print(f"錯誤：標準化參數長度不符，期望 {expected}，實際 mean={mean.size}、std={std.size}")
        sys.exit(1)

    # 避免除以零（StandardScaler 對零變異特徵的 scale 本就為 1，此處再保險一次）
    std = np.where(std == 0, 1.0, std).astype(np.float32)
    return mean, std, window_size, num_axes


def convert_tflite_to_header(input_path=DEFAULT_TFLITE_PATH,
                             output_path=DEFAULT_HEADER_PATH,
                             scaler_path=DEFAULT_SCALER_PATH):
    """
    將 TFLite 模型與標準化參數轉換為 C 語言標頭檔

    Args:
        input_path:  .tflite 檔案路徑
        output_path: .h 輸出檔案路徑
        scaler_path: scaler_params.npz 路徑
    """
    # 檢查輸入檔案是否存在
    if not os.path.exists(input_path):
        print(f"錯誤：找不到輸入檔案 '{input_path}'")
        sys.exit(1)

    # 讀取 TFLite 模型二進位數據
    with open(input_path, "rb") as f:
        model_bytes = f.read()

    mean, std, window_size, num_axes = load_scaler(scaler_path)
    input_size = window_size * num_axes

    model_size = len(model_bytes)
    print(f"輸入檔案：{input_path}")
    print(f"標準化參數：{scaler_path}")
    print(f"模型大小：{model_size} bytes ({model_size / 1024:.1f} KB)")

    lines = []
    lines.append("/**")
    lines.append(" * 跌倒偵測 TFLite 模型 C 標頭檔 - 自動生成，請勿手動修改")
    lines.append(f" * 來源檔案：{os.path.basename(input_path)}、{os.path.basename(scaler_path)}")
    lines.append(f" * 生成時間：{datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    lines.append(f" * 模型大小：{model_size} bytes ({model_size / 1024:.1f} KB)，float32 輸入/輸出")
    lines.append(f" * 輸入：{window_size} 樣本 x {num_axes} 軸 = {input_size} 特徵")
    lines.append(" *   排列：[ax_0, ay_0, az_0, gx_0, gy_0, gz_0, ax_1, ...]（時間由舊到新）")
    lines.append(" *   單位：加速度 m/s²、角速度 度/秒；輸入前需做 (x - mean[i]) / std[i]")
    lines.append(" * 輸出：跌倒機率 (0.0 - 1.0)")
    lines.append(" *")
    lines.append(" * 由 esp32/smart_care_system/fall_detection.cpp 以 __has_include 自動引用")
    lines.append(" */")
    lines.append("")
    lines.append(f"#ifndef {GUARD_NAME}")
    lines.append(f"#define {GUARD_NAME}")
    lines.append("")
    lines.append(f"#define FALL_MODEL_WINDOW_SIZE {window_size}")
    lines.append(f"#define FALL_MODEL_NUM_AXES {num_axes}")
    lines.append(f"#define FALL_MODEL_INPUT_SIZE {input_size}")
    lines.append("")
    lines.append(f"const unsigned int {MODEL_VAR}_len = {model_size};")
    lines.append(f"alignas(16) const unsigned char {MODEL_VAR}[] = {{")

    # 將二進位數據轉換為十六進位格式，每行 12 個位元組
    bytes_per_line = 12
    for i in range(0, model_size, bytes_per_line):
        chunk = model_bytes[i : i + bytes_per_line]
        hex_values = ", ".join(f"0x{b:02x}" for b in chunk)
        trailing = "," if i + bytes_per_line < model_size else ""
        lines.append(f"    {hex_values}{trailing}")
    lines.append("};")
    lines.append("")

    # 標準化參數（Z-score）
    lines.append("// StandardScaler 平均值（每個特徵一個）")
    lines.append(f"const float {MEAN_VAR}[FALL_MODEL_INPUT_SIZE] = {{")
    lines.extend(_format_float_array(mean))
    lines.append("};")
    lines.append("")
    lines.append("// StandardScaler 標準差（每個特徵一個）")
    lines.append(f"const float {STD_VAR}[FALL_MODEL_INPUT_SIZE] = {{")
    lines.extend(_format_float_array(std))
    lines.append("};")
    lines.append("")
    lines.append(f"#endif  // {GUARD_NAME}")
    lines.append("")

    # 寫入標頭檔（UTF-8，避免 Windows 預設編碼造成中文亂碼或錯誤）
    out_dir = os.path.dirname(os.path.abspath(output_path))
    os.makedirs(out_dir, exist_ok=True)
    with open(output_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))

    print(f"輸出檔案：{output_path}")
    print(f"模型陣列：{MODEL_VAR}（長度 {MODEL_VAR}_len = {model_size}）")
    print(f"標準化陣列：{MEAN_VAR}、{STD_VAR}（各 {input_size} 個 float）")
    print("轉換完成！")
    return output_path


def main():
    parser = argparse.ArgumentParser(
        description="將跌倒偵測 TFLite 模型與標準化參數轉為 ESP32 用 C 標頭檔"
    )
    parser.add_argument("input_path", nargs="?", default=DEFAULT_TFLITE_PATH,
                        help="輸入 .tflite 檔案（預設：ai_model/fall_detection.tflite）")
    parser.add_argument("output_path", nargs="?", default=DEFAULT_HEADER_PATH,
                        help="輸出 .h 檔案（預設：esp32/smart_care_system/fall_detection_model.h）")
    parser.add_argument("--scaler", dest="scaler_path", default=DEFAULT_SCALER_PATH,
                        help="scaler_params.npz 路徑（預設：ai_model/scaler_params.npz）")
    args = parser.parse_args()

    convert_tflite_to_header(args.input_path, args.output_path, args.scaler_path)


if __name__ == "__main__":
    main()
