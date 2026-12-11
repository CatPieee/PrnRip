#pragma once
#include <cstdint>

namespace prnrip {
/**
 * @brief 文件中每位置、每通道的编码容量，与实际启用的喷射档位分开
 * @note 当前逻辑模型允许 1/2/3/4/8 位；这不代表所有位深都有可输出的设备模式。
 *       尤其 3bpp 需单独定义跨字节位流，现有 prn_core 不支持直接写入。
 */
struct RasterEncoding {
    std::uint32_t bitsPerSample = 2; ///< 每通道每位置占用的位数，不是源图位深
};

/// 校验逻辑模型支持的位深；非法值抛 std::invalid_argument。
void validateRasterEncoding(RasterEncoding encoding);
}
