#include "prnrip/mode/PrintMode.h"
#include <stdexcept>

const prnrip::PrintModeSpec& prnrip::printModeSpec(PrintMode mode)
{
    // 默认数据只准备一次。以后新增模式可拥有更多编码槽和不同的有效响应表。
    static const PrintModeSpec four{{2}, uniformDeviceLevels({2})};
    static const PrintModeSpec binary{{1}, uniformDeviceLevels({1})};
    switch (mode) {
    case PrintMode::s01Gray2: return four;
    case PrintMode::gray1: return binary;
    }
    throw std::invalid_argument("Unsupported print mode");
}
