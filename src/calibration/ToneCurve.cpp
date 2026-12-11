// 校准在连续请求域进行。曲线描述目标请求对应的设备请求，每两个控制点之间线性插值。
#include "../ParallelRows.h"
#include "prnrip/tone/ToneCurve.h"
#include "../ToneValidation.h"
#include "../halftone/ToneOperations.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

void prnrip::validateToneCurve(const std::vector<TonePoint>& points)
{
    if (points.empty()) return;
    if (points.size() < 2 || points.front().input != 0 || points.back().input != 1)
        throw std::invalid_argument("Tone curve needs at least two points covering input 0..1");
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& point = points[i];
        if (!std::isfinite(point.input) || !std::isfinite(point.output) ||
            point.input < 0 || point.input > 1 || point.output < 0 || point.output > 1)
            throw std::invalid_argument("Tone curve coordinates must be finite and within 0..1");
        if (i > 0 && (point.input <= points[i-1].input || point.output < points[i-1].output))
            throw std::invalid_argument("Tone curve input must increase and output must not decrease");
    }
}

cv::Mat prnrip::applyToneCurve(const cv::Mat& tone, const std::vector<TonePoint>& points)
{
    detail::validateTonePlane(tone);
    validateToneCurve(points);
    return detail::applyToneCurveValidated(tone,points);
}

cv::Mat prnrip::detail::applyToneCurveValidated(const cv::Mat& tone,const std::vector<TonePoint>& points)
{
    if (points.empty()) return tone;

    cv::Mat corrected(tone.size(), CV_32FC1);
    detail::parallelRows(tone.rows,tone.cols,[&](const cv::Range& range) {
        for (int y = range.start; y < range.end; ++y) {
            const auto* source = tone.ptr<float>(y);
            auto* output = corrected.ptr<float>(y);
            for (int x = 0; x < tone.cols; ++x) {
                // 1. upper_bound 找到输入值右侧的控制点。端点 1 直接使用最后一个输出值。
                const auto right = std::upper_bound(points.begin(), points.end(), source[x],
                    [](float value, const TonePoint& point) { return value < point.input; });
                if (right == points.end()) {
                    output[x] = points.back().output;
                    continue;
                }
                // 2. 输入已被校验为 0～1，曲线覆盖两端，所以这里必然有左侧控制点。
                const auto& left = *(right-1);
                const double fraction = (double(source[x])-left.input)/(double(right->input)-left.input);
                output[x] = static_cast<float>(left.output + fraction*(double(right->output)-left.output));
            }
        }
    });
    return corrected;
}
