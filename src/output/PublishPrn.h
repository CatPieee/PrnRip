#pragma once
#include "prnrip/mode/RasterEncoding.h"
#include <opencv2/core/mat.hpp>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

namespace prnrip {

/// 公共发布实现：所有 raw 平面同尺寸、CV_8UC1、适合 encoding，DPI 为正；布局按行再按平面顺序。
/// 由灰度与 CMYK 模式适配器调用，仍采用相同的零填充和禁止覆盖发布机制。
void publishRaster(const std::filesystem::path& output, const std::vector<cv::Mat>& planes,
                   RasterEncoding encoding, std::uint32_t dpiX, std::uint32_t dpiY);

/// 同步条带生产/消费。produce(y,rows) 接收完整目标网格中的起始行及所需行数，
/// 返回按文件槽位排列、同宽且恰好 rows 行的 raw 平面；可为共享像素的 ROI。
/// 返回后立即校验、打包并顺序写入，在回调返回至本带消费完成期间不可改写这些像素。
/// raw 工作集最多 256 行，目标约 8 MiB（单行超出时至少一行）；几何重采样仍由调用者在全局网格完成。
void publishRasterBands(const std::filesystem::path& output, cv::Size size, std::uint32_t colors,
                        RasterEncoding encoding, std::uint32_t dpiX, std::uint32_t dpiY,
                        const std::function<std::vector<cv::Mat>(int y, int rows)>& produce);

/**
 * @brief publishGray 按当前 48 字节软件布局写出一张单通道设备码图
 * @param output 目标 PRN 路径，父目录须已存在；成功时获得完整文件。
 * @param plane 已量化的非空二维 CV_8UC1，值须适合编码容量。
 * @param encoding 文件位深；此适配复用 prn_core 的 1/2/4/8 位打包，3 位未接入。
 * @param dpiX 横向输出 DPI，由上层校验为正数。
 * @param dpiY 纵向输出 DPI，由上层校验为正数。
 * @throws std::exception Writer、临时目录创建或最终文件发布失败时抛出。
 * @note 目标已存在时发布失败。写到一半的文件留在临时目录中，
 *       退出函数时由目录对象尝试清理，只有写完关闭的文件才进入目标路径。
 */
void publishGray(const std::filesystem::path& output, const cv::Mat& plane,
                 RasterEncoding encoding, std::uint32_t dpiX, std::uint32_t dpiY);
}
