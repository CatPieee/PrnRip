// 单通道基线算法。只看当前位置的灰度，按极性做四级量化。
#include "../ParallelRows.h"
#include "GrayQuantizer.h"

cv::Mat prnrip::quantizeGray2(const cv::Mat& gray, Polarity polarity)
{
    // 每个设备码先占一个 uint8_t，后续 Writer 再按 2bpp 压入文件字节。
    cv::Mat plane(gray.size(), CV_8UC1);
    prnrip::detail::parallelRows(gray.rows,gray.cols,[&](const cv::Range& range) {
        for (int y = range.start; y < range.end; ++y) {
            // 逐行取指针可以正确处理 ROI 或行末有额外跨度的输入矩阵。
            const auto* source = gray.ptr<std::uint8_t>(y);
            auto* codes = plane.ptr<std::uint8_t>(y);
            for (int x = 0; x < gray.cols; ++x) {
                const int value = polarity == Polarity::direct ? source[x] : 255 - source[x];
                // 相当于将 3*v/255 四舍五入。边界为 43、128、213，端点映射到 0 和 3。
                codes[x] = static_cast<std::uint8_t>((3 * value + 127) / 255);
            }
        }
    });
    return plane;
}
