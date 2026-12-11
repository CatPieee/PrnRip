// 最近档量化按响应距离选码，不能把 raw 整数本身当作线性响应。
#include "../ParallelRows.h"
#include "prnrip/tone/Halftone.h"
#include "../ToneValidation.h"
#include <algorithm>

cv::Mat prnrip::quantizeNearest(const cv::Mat& tone, RasterEncoding encoding, const DeviceLevels& levels)
{
    detail::validateTonePlane(tone);
    validateDeviceLevels(encoding, levels);
    // 1. 响应表已覆盖 0～1，upper_bound 在非末端时必然存在左邻点。
    cv::Mat codes(tone.size(), CV_8UC1);
    detail::parallelRows(tone.rows,tone.cols,[&](const cv::Range& range) {
        for (int y = range.start; y < range.end; ++y) {
            const auto* source = tone.ptr<float>(y);
            auto* output = codes.ptr<unsigned char>(y);
            for (int x = 0; x < tone.cols; ++x) {
                const auto right = std::upper_bound(levels.begin(), levels.end(), source[x],
                    [](float value, const DeviceLevel& level) { return value < level.response; });
                if (right == levels.end()) {
                    output[x] = static_cast<unsigned char>(levels.back().code);
                    continue;
                }
                const auto& left = *(right-1);
                // 2. 用响应距离比较，平局取高响应；写回的是配置中的 raw 码。
                const bool higher = double(right->response)-source[x] <= double(source[x])-left.response;
                output[x] = static_cast<unsigned char>(higher ? right->code : left.code);
            }
        }
    });
    return codes;
}
