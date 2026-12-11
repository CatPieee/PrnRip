// 模式结构合法与当前执行器支持是两道检查；这里只接固定四墨、2bpp 参考链。
#include "prnrip/mode/CmykMode.h"
#include "prnrip/mode/ChannelMap.h"
#include <algorithm>
#include <stdexcept>

namespace {
bool equalLevels(const prnrip::DeviceLevels& a,const prnrip::DeviceLevels& b)
{
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](const auto& x,const auto& y){
        return x.code==y.code && x.response==y.response;
    });
}
}

prnrip::PreparedCmykMode::PreparedCmykMode(const CmykRipJob& job)
    :mode_(job.rasterMode?*job.rasterMode:cmyk2ReferenceMode()),channels_(job.channels)
{
    // 1. 校验结构，再编译逻辑 CMYK → 输出 slot 的排列，拒绝虚构的额外墨色或其他位深。
    validateRasterModeDefinition(mode_);
    if(mode_.encoding.bitsPerSample!=2)
        throw std::invalid_argument("CMYK execution supports only 2bpp raster modes");
    const std::vector<std::string> sourceIds{"C","M","Y","K"};
    const auto indices=resolveOutputChannelMap(sourceIds,mode_);
    for(std::size_t slot=0;slot<4;++slot){
        indices_[slot]=indices[slot];outputOrder_[slot]=sourceIds[indices[slot]];
    }

    // 2. 参数始终按逻辑墨色关联，与 inks/绑定 vector 的排列无关。
    for(std::size_t c=0;c<4;++c){
        auto ink=std::find_if(mode_.inks.begin(),mode_.inks.end(),[c](const auto& i){return i.id==cmykChannelIds[c];});
        validateToneCurve(channels_[c].curve);
        if(channels_[c].levels){
            validateDeviceLevels(mode_.encoding,*channels_[c].levels);
            if(job.rasterMode && !equalLevels(*channels_[c].levels,ink->levels))
                throw std::invalid_argument("Per-job levels conflict with the explicit raster mode for ink: "+ink->id);
            ink->levels=*channels_[c].levels;
        }
        // 3. 执行和交付读取同一份解析结果；不再用 uniform 默认值伪装实际有效档位。
        channels_[c].levels=ink->levels;
    }
}
