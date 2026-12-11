#pragma once
#include "prnrip/image/ImageReader.h"
#include <filesystem>

namespace prnrip {

//============================================================
// 各格式的内部解码入口
// ImageReader.cpp 已按签名选择格式，各入口再检查具体子类型。
//============================================================

/**
 * @brief readPng 按请求读取 gray8 或 RGB/RGBA8 PNG，支持的透明输入合成白底
 * @param path 已经由文件签名识别为 PNG 的输入路径。
 * @param mode grayOnly 保持无透明灰度契约；rgbOnly 允许支持的彩色透明输入。
 * @return 左上原点的灰度或 R/G/B 图，以及可用的源 DPI、嵌入 ICC。
 * @throws std::exception 文件、元数据或类型不满足当前解码要求时抛出。
 */
SourceImage readPng(const std::filesystem::path& path, ImageReadMode mode);

/**
 * @brief readBmp 展开灰度调色板或读取 RGB24，并统一上下行方向
 * @param path 已经由文件签名识别为 BMP 的输入路径。
 * @param mode grayOnly 展开灰度调色板，rgbOnly 读取 RGB24。
 * @return 灰度或 RGB 矩阵和源元数据，V5 头中的嵌入 ICC 随图保存。
 * @throws std::exception 文件截断、调色板含彩色或其他子类型超出支持范围时抛出。
 */
SourceImage readBmp(const std::filesystem::path& path, ImageReadMode mode);

/**
 * @brief readTiff 读取单页条带 gray/RGB8，明确标记 Alpha 的 RGBA8 合成白底
 * @param path 已经由文件签名识别为经典 TIFF 或 BigTIFF 的输入路径。
 * @param mode 显式要求灰度或彩色，不进行隐式转灰和 ICC 变换。
 * @return 指定模式的灰度或 RGB 图；方向归一化，旋转换轴时源 DPI 也换轴。
 * @throws std::exception 文件损坏、压缩解码失败、位深或页面布局超出支持范围时抛出。
 */
SourceImage readTiff(const std::filesystem::path& path, ImageReadMode mode);
/// 8 位灰度/RGB/YCbCr JPEG；提取 ICC、密度与 EXIF 方向，不接受 CMYK/YCCK。
SourceImage readJpeg(const std::filesystem::path& path, ImageReadMode mode);
}
