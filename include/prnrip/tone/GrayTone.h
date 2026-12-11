#pragma once
#include "prnrip/gray/RipJob.h"
#include <opencv2/core/mat.hpp>

namespace prnrip {

/**
 * @brief grayToTone 将设备网格上的源灰度转换成归一化连续请求
 * @param gray 非空二维 CV_8UC1 或 CV_32FC1，样本须为有限的 0～255，支持 ROI。
 *             浮点输入可以携带重采样后的 127.5 等小数灰度。
 * @param polarity direct 使用 gray/255，reverse 使用 1-gray/255。
 * @return 新分配的同尺寸 CV_32FC1，值为 0～1，源像素保持原值。
 * @throws std::invalid_argument 类型、范围或极性不合法时抛出。
 * @note 0/1 表示最低/最高的名义设备请求，真实滴量和布面颜色需按模式确认。
 */
cv::Mat grayToTone(const cv::Mat& gray, Polarity polarity);

} // namespace prnrip
