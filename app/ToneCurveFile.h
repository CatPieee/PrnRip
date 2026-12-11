#pragma once
#include "prnrip/tone/ToneCurve.h"
#include <filesystem>

/**
 * @brief readToneCurveFile 读取用户提供的两列校准控制点
 * @param path 文本 CSV 路径，每行 input,output，单位均为 0～1。
 *             可有 input,output 表头、空行和以 # 开头的整行注释，小数点使用句点。
 * @return 已通过 validateToneCurve 检查的非空控制点序列。
 * @throws std::exception 打开、读取、行格式或控制点定义不合法时抛出。
 * @note 文件描述“目标请求 → 设备请求”，测量数据须先转换成这个方向的控制点。
 */
std::vector<prnrip::TonePoint> readToneCurveFile(const std::filesystem::path& path);
