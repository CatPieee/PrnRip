#pragma once

#include "prnrip/gray/RipJob.h"
#include <opencv2/core/mat.hpp>
#include <cstdint>
#include <filesystem>

namespace prnrip {

/// 首版内存接口的作业参数，与 writeS01Gray2 配套使用。
struct GrayJob {
    std::uint32_t dpiX; ///< 横向输出 DPI，调用方须设置为正数
    std::uint32_t dpiY; ///< 纵向输出 DPI，调用方须设置为正数
    Polarity polarity; ///< direct 正向量化，reverse 先对灰度取反
};

/**
 * @brief writeS01Gray2 将一张内存灰度图写成 S01 单通道 2bpp PRN
 *
 * 这是首版调用方式。函数内部补上 SourceImage 和模式信息，再调用 writePrn，
 * 因此该入口与统一作业入口使用同一套量化和写出逻辑。
 *
 * @param gray 已位于设备网格上的非空二维 CV_8UC1，源灰度为 0～255，支持 ROI 行跨度。
 * @param job 三个字段都须由调用方赋值，横纵 DPI 大于零。
 * @param output 新 PRN 的路径，父目录须存在，目标文件须为空闲路径。
 * @throws std::exception 校验、分配、写出或发布失败时抛出。
 * @note gray 按 OpenCV 的共享内存规则传递，调用期间须保证内容稳定。
 * @see writePrn
 */
void writeS01Gray2(const cv::Mat& gray, const GrayJob& job,
                   const std::filesystem::path& output);

} // namespace prnrip
