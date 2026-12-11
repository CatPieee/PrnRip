// 几何只处理连续平面，不依赖 ICC 引擎、板卡墨路或具体加网算法。
#include "prnrip/geometry/InkGeometry.h"
#include "Resample.h"
#include <opencv2/core.hpp>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

prnrip::ContinuousInkImage prnrip::resampleContinuousInk(const ContinuousInkImage& source,
                                                        cv::Size targetSize)
{
    // 1. 当前入口需要完整源图；只拿到一个 band 无法正确计算缩放邻域和全局位置。
    if (source.origin != cv::Point(0,0) || source.fullSize.width <= 0 || source.fullSize.height <= 0 ||
        targetSize.width <= 0 || targetSize.height <= 0 || source.planes.empty())
        throw std::invalid_argument("Ink resampling requires a complete positive source and target grid");
    std::set<std::string> names;
    for (const auto& plane : source.planes) {
        if (plane.id.empty() || !names.insert(plane.id).second || plane.samples.dims != 2 ||
            plane.samples.type() != CV_32FC1 || plane.samples.size() != source.fullSize)
            throw std::invalid_argument("Expected unique ink names and full-size float planes");
        for (int y=0; y<plane.samples.rows; ++y) {
            const auto* row=plane.samples.ptr<float>(y);
            for (int x=0; x<plane.samples.cols; ++x)
                if (!std::isfinite(row[x]) || row[x]<0 || row[x]>1)
                    throw std::invalid_argument("Continuous ink samples must be finite within 0..1");
        }
    }
    // 2. 每路独立滤波，不混合通道。只保留一张正在计算的临时平面，结果拥有自己的像素。
    ContinuousInkImage result{targetSize,{0,0},{}};
    for (const auto& plane : source.planes) {
        cv::Mat samples = source.fullSize == targetSize ? plane.samples.clone()
                         : detail::resampleFloat32(plane.samples,targetSize);
        // 加权平均的理论范围是 0..1，钳掉浮点运算产生的微小越界。
        cv::max(samples,0,samples); cv::min(samples,1,samples);
        result.planes.push_back({plane.id,std::move(samples)});
    }
    return result;
}
