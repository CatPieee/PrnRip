// 物理尺寸到设备格数的换算，CLI 预览作业和核心计算都使用同一个入口。
#include "prnrip/geometry/DeviceGrid.h"
#include "prnrip/gray/RipJob.h"
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {

/**
 * @brief 将一条轴的毫米长度换成可被 OpenCV 表示的整数像素数
 * @param millimeters 期望的物理长度，须是有限正数。
 * @param dpi 该轴已校验的正数设备 DPI。
 * @return 四舍五入后的格数，范围为 1～INT_MAX。
 */
int pixelsForLength(double millimeters, std::uint32_t dpi)
{
    if (!std::isfinite(millimeters) || millimeters <= 0)
        throw std::invalid_argument("Physical dimensions must be finite positive millimeters");
    // 先用浮点计算并验证结果，再转 int，避免无穷大或越界值被强制转换。
    const double pixels = std::round(millimeters * dpi / 25.4);
    if (!std::isfinite(pixels) || pixels < 1 || pixels > std::numeric_limits<int>::max())
        throw std::invalid_argument("Physical dimensions produce a device grid outside 1..INT_MAX");
    return static_cast<int>(pixels);
}
}

cv::Size prnrip::resolveDeviceSize(cv::Size sourceSize, const RipJob& job)
{
    return resolveDeviceSize(sourceSize, job.dpiX, job.dpiY, job.physicalSize);
}

cv::Size prnrip::resolveDeviceSize(cv::Size sourceSize, std::uint32_t dpiX, std::uint32_t dpiY,
                                  const std::optional<PhysicalSize>& physicalSize)
{
    if (sourceSize.width <= 0 || sourceSize.height <= 0)
        throw std::invalid_argument("Source dimensions must be positive");
    if (dpiX == 0 || dpiY == 0)
        throw std::invalid_argument("Both DPI values must be positive");
    if (!physicalSize) return sourceSize;

    return {pixelsForLength(physicalSize->widthMm, dpiX),
            pixelsForLength(physicalSize->heightMm, dpiY)};
}
