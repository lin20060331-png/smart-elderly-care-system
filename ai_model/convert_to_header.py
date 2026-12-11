"""
TFLite 模型轉換工具 - 將 .tflite 檔案轉換為 C 語言標頭陣列

用途：供 ESP32 等嵌入式系統直接將模型編譯進韌體

使用方式：
    python convert_to_header.py fall_detection.tflite fall_detection_model.h

參數：
    input_path  - 輸入的 .tflite 模型檔案路徑
    output_path - 輸出的 .h 標頭檔路徑（可選，預設為同名 .h）
"""

import sys
import os
import datetime


def convert_tflite_to_header(input_path, output_path=None, var_name=None):
    """
    將 TFLite 模型檔案轉換為 C 語言標頭陣列

    Args:
        input_path:  .tflite 檔案路徑
        output_path: .h 輸出檔案路徑（預設為輸入檔名 + .h）
        var_name:    C 陣列變數名稱（預設從檔名推導）
    """
    # 檢查輸入檔案是否存在
    if not os.path.exists(input_path):
        print(f"錯誤：找不到輸入檔案 '{input_path}'")
        sys.exit(1)

    # 推導輸出路徑和變數名稱
    base_name = os.path.splitext(os.path.basename(input_path))[0]
    if output_path is None:
        output_path = os.path.splitext(input_path)[0] + "_model.h"
    if var_name is None:
        # 將檔名中的特殊字元替換為底線，作為合法的 C 變數名稱
        var_name = base_name.replace("-", "_").replace(".", "_") + "_model"

    # 讀取 TFLite 模型二進位數據
    with open(input_path, "rb") as f:
        model_bytes = f.read()

    model_size = len(model_bytes)
    print(f"輸入檔案：{input_path}")
    print(f"模型大小：{model_size} bytes ({model_size / 1024:.1f} KB)")

    # 生成 C 標頭檔內容
    guard_name = var_name.upper() + "_H"

    lines = []
    lines.append("/**")
    lines.append(f" * TFLite 模型 C 標頭檔 - 自動生成")
    lines.append(f" * 來源檔案：{os.path.basename(input_path)}")
    lines.append(f" * 生成時間：{datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
    lines.append(f" * 模型大小：{model_size} bytes ({model_size / 1024:.1f} KB)")
    lines.append(" *")
    lines.append(" * 使用方式（ESP32 + TFLite Micro）：")
    lines.append(f" *   #include \"{os.path.basename(output_path)}\"")
    lines.append(f" *   const tflite::Model* model = tflite::GetModel({var_name});")
    lines.append(" */")
    lines.append("")
    lines.append(f"#ifndef {guard_name}")
    lines.append(f"#define {guard_name}")
    lines.append("")
    lines.append(f"const unsigned int {var_name}_len = {model_size};")
    lines.append(f"alignas(8) const unsigned char {var_name}[] = {{")

    # 將二進位數據轉換為十六進位格式，每行 12 個位元組
    bytes_per_line = 12
    for i in range(0, model_size, bytes_per_line):
        chunk = model_bytes[i : i + bytes_per_line]
        hex_values = ", ".join(f"0x{b:02x}" for b in chunk)
        trailing = "," if i + bytes_per_line < model_size else ""
        lines.append(f"    {hex_values}{trailing}")

    lines.append("};")
    lines.append("")
    lines.append(f"#endif  // {guard_name}")
    lines.append("")

    # 寫入標頭檔
    header_content = "\n".join(lines)
    with open(output_path, "w") as f:
        f.write(header_content)

    print(f"輸出檔案：{output_path}")
    print(f"變數名稱：{var_name}")
    print(f"陣列長度：{var_name}_len = {model_size}")
    print("轉換完成！")


def main():
    if len(sys.argv) < 2:
        print("使用方式：python convert_to_header.py <input.tflite> [output.h] [var_name]")
        print("")
        print("範例：")
        print("  python convert_to_header.py fall_detection.tflite")
        print("  python convert_to_header.py fall_detection.tflite my_model.h")
        print("  python convert_to_header.py fall_detection.tflite my_model.h my_model_data")
        sys.exit(1)

    input_path = sys.argv[1]
    output_path = sys.argv[2] if len(sys.argv) > 2 else None
    var_name = sys.argv[3] if len(sys.argv) > 3 else None

    convert_tflite_to_header(input_path, output_path, var_name)


if __name__ == "__main__":
    main()
