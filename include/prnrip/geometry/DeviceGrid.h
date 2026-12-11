#pragma once
#include "prnrip/geometry/GeometrySettings.h"
#include <opencv2/core/types.hpp>
#include <cstdint>
#include <optional>

namespace prnrip {
struct RipJob;

/// 灰度和彩色共用的几何入口。DPI 须均为正；不提供毫米矩形时保留 sourceSize。
cv::Size resolveDeviceSize(cv::Size sourceSize, std::uint32_t dpiX, std::uint32_t dpiY,
                           const std::optional<PhysicalSize>& physicalSize = {});

/**
 * @brief resolveDeviceSize 计算本次作业的设备网格宽高
 * @param sourceSize 方向归一后的源图像素尺寸，宽高须为正数。
 * @param job 横纵 DPI 与可选的物理宽高。毫米宽高按轴换算，并四舍五入到最近的格数。
 * @return 目标像素尺寸。未指定物理尺寸时返回 sourceSize。
 * @throws std::invalid_argument DPI/毫米值非法、换算后小于一格或超过 int 尺寸范围时抛出。
 * @note 宽和高均由作业指定，按目标矩形分别缩放；实际毫米尺寸由取整后的格数和 DPI 决定。
 */
cv::Size resolveDeviceSize(cv::Size sourceSize, const RipJob& job);

} // namespace prnrip
