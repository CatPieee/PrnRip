#pragma once
#include "prnrip/gray/RipJob.h"
#include <opencv2/core/mat.hpp>

namespace prnrip {

/**
 * @brief quantizeGray2 将每个源灰度独立量化为一个 2bpp 设备码
 * @param gray 已由 writePrn 校验的非空二维 CV_8UC1，值为 0～255。
 * @param polarity direct 直接使用灰度，reverse 先算 255-gray。
 * @return 新分配的同尺寸 CV_8UC1，每个元素为 0～3，输入像素保持原值。
 * @note 公式为整数除法 (3*v+127)/255。这里在内存中每码占一字节，
 *       输出文件时由 Writer 将四个码打包进一个字节。
 */
cv::Mat quantizeGray2(const cv::Mat& gray, Polarity polarity);
}
