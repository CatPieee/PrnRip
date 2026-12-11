#pragma once
#include "prnrip/image/SourceImage.h"
#include <filesystem>

namespace prnrip {

/// 显式选择允许的颜色模型，不进行隐式转灰或 ICC 转换。
enum class ImageReadMode { grayOnly, rgbOnly };

/**
 * @brief readImage 读取灰度 PNG、BMP、TIFF 或 JPEG，并统一像素方向
 *
 * 根据文件开头的签名选择解码器。BMP 会展开灰度调色板，TIFF 会按
 * 黑白定义和方向标签调整像素；返回后统一为左上原点的 0～255 灰度图。
 *
 * @param path 输入文件路径，文件须已存在；扩展名可以与格式名不同。
 * @return 包含 CV_8UC1 像素和源 DPI、原始方向、嵌入 ICC 的 SourceImage。
 *         宽高等于归一方向后的图像尺寸。
 * @throws std::exception 打开或解码失败、文件损坏、位深或颜色类型超出当前支持范围时抛出。
 * @note 本函数完成读图和方向归一化；输出 DPI 在调用 writePrn 时由 RipJob 给出。
 *       JPEG 提取 ICC/EXIF 并拒绝 CMYK/YCCK，支持的子类型及限制见 docs/gray-pipeline.md。
 */
SourceImage readImage(const std::filesystem::path& path);

/** @brief 按指定模式读取同类 PNG/BMP/TIFF/JPEG；RGB 统一为 R/G/B 顺序 CV_8UC3。
 * PNG RGBA8／透明色与明确标记 Alpha 的 TIFF RGBA8 在源编码值上合成白底，保留 ICC。
 * Alpha 不作为墨路传入后续颜色变换；不支持的透明度子类型仍明确拒绝。
 * @note 默认无模式重载保持原有 grayOnly 契约，RGB 支持范围见颜色阶段文档。 */
SourceImage readImage(const std::filesystem::path& path, ImageReadMode mode);

} // namespace prnrip
