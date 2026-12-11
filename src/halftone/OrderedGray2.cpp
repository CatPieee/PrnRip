// 固定网屏让选码结果可复现。只读阈值表共享给各调用，函数状态完全由输入与全局原点决定。
#include "../ParallelRows.h"
#include "prnrip/tone/Halftone.h"
#include "../ToneValidation.h"
#include "ToneOperations.h"
#include <opencv2/core/hal/intrin.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
// 0～63 每个秩值恰好出现一次，中点阈值取 (rank+0.5)/64。
// 阈值的空间顺序分散高低档位置，逐渐提高请求时，更多位置会切换到高档。
constexpr std::array<unsigned char, 64> bayer8{
     0, 48, 12, 60,  3, 51, 15, 63,
    32, 16, 44, 28, 35, 19, 47, 31,
     8, 56,  4, 52, 11, 59,  7, 55,
    40, 24, 36, 20, 43, 27, 39, 23,
     2, 50, 14, 62,  1, 49, 13, 61,
    34, 18, 46, 30, 33, 17, 45, 29,
    10, 58,  6, 54,  9, 57,  5, 53,
    42, 26, 38, 22, 41, 25, 37, 21
};
}

cv::Mat prnrip::orderedGray(const cv::Mat& tone, RasterEncoding encoding,
                           const DeviceLevels& levels, cv::Point origin)
{
    detail::validateTonePlane(tone);
    validateDeviceLevels(encoding, levels);
    if (origin.x < 0 || origin.y < 0)
        throw std::invalid_argument("Screen origin must be nonnegative");
    return detail::orderedGrayValidated(tone,encoding,levels,origin);
}

cv::Mat prnrip::detail::orderedGrayValidated(const cv::Mat& tone,RasterEncoding encoding,
                                          const DeviceLevels& levels,cv::Point origin)
{
    // 1. 完整等距表保留原码轴算法及其 float 舍入，让现有 2bpp 输出逐字节稳定。
    const auto maxCode = (1u << encoding.bitsPerSample)-1;
    bool uniform = levels.size() == maxCode+1;
    for (std::size_t i = 0; uniform && i < levels.size(); ++i)
        uniform = levels[i].code == i && levels[i].response == float(i)/float(maxCode);
    cv::Mat codes(tone.size(), CV_8UC1);
    detail::parallelRows(tone.rows,tone.cols,[&](const cv::Range& range) {
        for (int y = range.start; y < range.end; ++y) {
            const auto* source = tone.ptr<float>(y);
            auto* output = codes.ptr<unsigned char>(y);
            // 先各自取模再相加，避免全局坐标很大时 origin+y 溢出。
            const int screenY = (origin.y%8 + y%8)%8;
            int x=0;
#if CV_SIMD128 && !defined(PRNRIP_DISABLE_TONE_SIMD)
            if(uniform) {
                float thresholds[8];
                for(int t=0;t<8;++t)thresholds[t]=(bayer8[screenY*8+(origin.x%8+t)%8]+0.5f)/64;
                const auto scale=cv::v_setall_f32(static_cast<float>(maxCode));
                const auto one=cv::v_setall_s32(1);
                const auto first=cv::v_load(thresholds),second=cv::v_load(thresholds+4);
                const auto select=[&](const float* input,const cv::v_float32x4& threshold) {
                    const auto scaled=cv::v_mul(cv::v_load(input),scale);
                    const auto low=cv::v_floor(scaled);
                    const auto fraction=cv::v_sub(scaled,cv::v_cvt_f32(low));
                    const auto choose=cv::v_and(cv::v_reinterpret_as_s32(cv::v_gt(fraction,threshold)),one);
                    return cv::v_add(low,choose);
                };
                for(;tone.cols-x>=16;x+=16) {
                    const auto a=select(source+x,first),b=select(source+x+4,second);
                    const auto c=select(source+x+8,first),d=select(source+x+12,second);
                    cv::v_store(output+x,cv::v_pack(cv::v_pack_u(a,b),cv::v_pack_u(c,d)));
                }
            }
#endif
            for (; x < tone.cols; ++x) {
                // 2. 阈值只由全局位置决定，分带与整图必须用相同的目标坐标。
                const int screenX = (origin.x%8 + x%8)%8;
                const float threshold = (bayer8[screenY*8+screenX]+0.5f)/64;
                if (uniform) {
                    const float scaled = source[x]*float(maxCode);
                    const auto low = static_cast<unsigned char>(std::floor(scaled));
                    const float highFraction = scaled-low;
                    output[x] = static_cast<unsigned char>(low + (highFraction > threshold));
                    continue;
                }
                // 3. 稀疏或不等距表按响应找邻档，再写入各自的 raw 码；不在整数码轴插值。
                const auto right = std::upper_bound(levels.begin(), levels.end(), source[x],
                    [](float value, const DeviceLevel& level) { return value < level.response; });
                if (right == levels.end()) {
                    output[x] = static_cast<unsigned char>(levels.back().code);
                    continue;
                }
                const auto& left = *(right-1);
                const double fraction = (double(source[x])-left.response)/(double(right->response)-left.response);
                output[x] = static_cast<unsigned char>(fraction > threshold ? right->code : left.code);
            }
        }
    });
    return codes;
}

cv::Mat prnrip::orderedGray2(const cv::Mat& tone, cv::Point origin)
{
    static const auto levels = uniformDeviceLevels({2});
    return orderedGray(tone, {2}, levels, origin);
}
