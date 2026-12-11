#pragma once
#include "prnrip/color/ColorSettings.h"
#include "prnrip/image/ContinuousInkImage.h"
#include "colorcontrol/IccTransform.h"
namespace prnrip {
/// 私有 CPU 适配。行缓冲复用，单上下文不并发；公开模型不绑定 RGB16 暂存策略。
class ColorControlAdapter {
public:
    ColorControlAdapter(const IccProfileData& source,const ColorSettings& settings);
    void convert(const cv::Mat& rgb8,ContinuousInkImage& output);
private:
    colorcontrol::IccTransform transform_;
    std::vector<std::uint16_t> input_,output_;
};
}
