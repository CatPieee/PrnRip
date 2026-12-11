// 编码只定义装得下哪些整数；有效档位另外定义这些整数的响应含义。
#include "prnrip/mode/DeviceLevels.h"
#include <array>
#include <cmath>
#include <stdexcept>

void prnrip::validateRasterEncoding(RasterEncoding encoding)
{
    const auto bits = encoding.bitsPerSample;
    if (bits != 1 && bits != 2 && bits != 3 && bits != 4 && bits != 8)
        throw std::invalid_argument("Logical encoding must be 1, 2, 3, 4 or 8 bits per sample");
}

void prnrip::validateDeviceLevels(RasterEncoding encoding, const DeviceLevels& levels)
{
    validateRasterEncoding(encoding);
    if (levels.size() < 2 || levels.front().response != 0 || levels.back().response != 1)
        throw std::invalid_argument("Device levels must contain at least two responses covering 0..1");
    const auto capacity = 1u << encoding.bitsPerSample;
    std::array<bool, 256> used{};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const auto& level = levels[i];
        // 先确认下标范围，再访问 used；配置错误不能触发数组越界。
        if (level.code >= capacity || used[level.code])
            throw std::invalid_argument("Device codes must be unique and fit the raster encoding");
        used[level.code] = true;
        if (!std::isfinite(level.response) || level.response < 0 || level.response > 1 ||
            (i && level.response <= levels[i-1].response))
            throw std::invalid_argument("Device responses must be finite and strictly increase within 0..1");
    }
}

prnrip::DeviceLevels prnrip::uniformDeviceLevels(RasterEncoding encoding)
{
    validateRasterEncoding(encoding);
    const auto count = 1u << encoding.bitsPerSample;
    DeviceLevels levels;
    levels.reserve(count);
    for (std::uint32_t code = 0; code < count; ++code)
        levels.push_back({code, float(code)/float(count-1)});
    return levels;
}
