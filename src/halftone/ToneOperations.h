#pragma once
#include "prnrip/tone/Halftone.h"
#include "prnrip/tone/ToneCurve.h"

namespace prnrip::detail {
// 私有同步计算边界。调用者必须已经校验 tone、曲线、编码、档位和非负 origin。
// applyToneCurve 的输出仍在 0..1，可直接送入 orderedGray，避免再次扫描。
cv::Mat applyToneCurveValidated(const cv::Mat& tone,const std::vector<TonePoint>& points);
cv::Mat orderedGrayValidated(const cv::Mat& tone,RasterEncoding encoding,
                             const DeviceLevels& levels,cv::Point origin);
}
