// 连续色料请求已经由 ICC 定义为 0～1，本层不再次套用灰度极性或 /255。
#include "prnrip/CmykRip.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/tone/Halftone.h"
#include "../ToneValidation.h"
#include "ToneOperations.h"
#include <algorithm>
#include <stdexcept>

prnrip::CmykRaster prnrip::rasterizeCmyk(const ContinuousInkImage& source,
                                        const std::array<CmykChannelSettings,4>& channels)
{
    CmykRipJob job;job.channels=channels;
    return rasterizeCmykWithMode(source,PreparedCmykMode(job));
}

prnrip::CmykRaster prnrip::rasterizeCmykWithMode(const ContinuousInkImage& source,
                                               const PreparedCmykMode& mode)
{
    const auto& channels=mode.logicalChannels();
    // 1. 按逻辑名称建立输入映射，先完整校验，防止重复/漏通道造成静默错墨。
    if(source.planes.size()!=4)throw std::invalid_argument("Expected exactly four C/M/Y/K planes");
    std::array<const cv::Mat*,4> inputs{};
    for(const auto& plane:source.planes) {
        const auto found=std::find(cmykChannelIds.begin(),cmykChannelIds.end(),plane.id);
        if(found==cmykChannelIds.end())throw std::invalid_argument("Unknown CMYK channel: "+plane.id);
        const auto index=std::size_t(found-cmykChannelIds.begin());
        if(inputs[index])throw std::invalid_argument("Repeated CMYK channel: "+plane.id);
        detail::validateTonePlane(plane.samples);
        inputs[index]=&plane.samples;
    }
    const auto size=inputs[0]->size();
    if(source.fullSize.width<=0 || source.fullSize.height<=0 || source.origin.x<0 || source.origin.y<0 ||
       source.origin.x>source.fullSize.width || source.origin.y>source.fullSize.height ||
       size.width>source.fullSize.width-source.origin.x || size.height>source.fullSize.height-source.origin.y)
        throw std::invalid_argument("CMYK region must fit the full grid");
    for(std::size_t c=0;c<4;++c) {
        if(inputs[c]->size()!=size)throw std::invalid_argument("CMYK plane sizes must match");
    }
    // 2. 每路复用同一条“曲线 → 有序加网”计算边界，传全局坐标以保留跨带相位。
    CmykRaster result{source.fullSize,source.origin,{}};
    for(std::size_t c=0;c<4;++c) {
        const auto corrected=detail::applyToneCurveValidated(*inputs[c],channels[c].curve);
        result.planes[c]=detail::orderedGrayValidated(corrected,mode.mode().encoding,*channels[c].levels,source.origin);
    }
    return result;
}
