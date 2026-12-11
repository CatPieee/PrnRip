#pragma once
#include <opencv2/core.hpp>
#include <cmath>
#include <stdexcept>

namespace prnrip::detail {

/// 连续请求在校准和加网之间共用的契约。
/// checkRange 的上限为开区间，且会转成矩阵的 float 类型，故使用 float 的下一个值来包含 1.0。
inline void validateTonePlane(const cv::Mat& tone)
{
    if (tone.empty() || tone.dims != 2 || tone.type() != CV_32FC1)
        throw std::invalid_argument("Expected a nonempty two-dimensional CV_32FC1 tone plane");
    if (!cv::checkRange(tone, true, nullptr, 0, std::nextafter(1.0f, 2.0f)))
        throw std::invalid_argument("Tone values must be finite and within 0..1");
}
}
