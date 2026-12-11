#pragma once
#include <opencv2/core/mat.hpp>

namespace prnrip {
namespace detail {
/// 共用的整图浮点滤波核：先横后纵，缩小面积平均、放大像素中心线性插值。
/// 输入须为已校验的 CV_32FC1，尺寸相同允许共享；不负责值域或颜色解释。
cv::Mat resampleFloat32(const cv::Mat& source, cv::Size targetSize);
}

/**
 * @brief resampleGray8 将源灰度图重采样到指定的设备网格
 * @param gray 已由作业入口校验的二维 CV_8UC1，方向已经归一。
 * @param targetSize 已由 resolveDeviceSize 校验的正数目标宽高。
 * @return 目标尺寸的 CV_8UC1；尺寸相同则共享输入像素。
 * @note 缩小按覆盖面积平均，放大按像素中心线性插值。两轴都在浮点中计算，
 *       完成后用 OpenCV convertTo 统一舍入到 8 位灰度，再进入原有整数四级量化。
 */
cv::Mat resampleGray8(const cv::Mat& gray, cv::Size targetSize);

/**
 * @brief resampleGray32 保留设备网格上的小数灰度，供连续阶调路径使用
 * @param gray 已校验的二维 CV_8UC1 源图。
 * @param targetSize 经过 resolveDeviceSize 校验的目标尺寸。
 * @return CV_32FC1，数值仍为源灰度单位 0～255。尺寸相同也会转换到浮点。
 * @note 两轴滤波与 resampleGray8 共用实现，返回前保留小数，随后由 grayToTone 归一化。
 */
cv::Mat resampleGray32(const cv::Mat& gray, cv::Size targetSize);

} // namespace prnrip
