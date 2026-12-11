#pragma once
#include <cmath>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace prnrip_cli {
/// 灰度和彩色命令共用毫米解析：完整消费文本，固定小数点，拒绝非有限数和非正数。
inline double parseMillimeters(std::string_view text)
{
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    double value=0;
    if (!(stream >> std::noskipws >> value) || !stream.eof() || !std::isfinite(value) || value<=0)
        throw std::invalid_argument("Millimeters must be a finite positive number");
    return value;
}
}
