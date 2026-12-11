#pragma once
#include "prnrip/mode/RasterMode.h"
#include <stdexcept>
#include <string_view>

/// 菜单、JSON 导出和既有 --output-order 使用同一参考模式构造规则。
inline prnrip::RasterModeDefinition referenceModeForOrder(std::string_view order) {
    if(order.size()!=4)throw std::invalid_argument("Output order must contain exactly C, M, Y and K");
    auto mode=prnrip::cmyk2ReferenceMode();mode.outputChannels.clear();
    for(std::uint32_t slot=0;slot<4;++slot)mode.outputChannels.push_back({slot,std::string(1,order[slot])});
    if(order!="CMYK")mode.id+="-"+std::string(order);
    prnrip::validateRasterModeDefinition(mode);return mode;
}
