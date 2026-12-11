#pragma once
#include "prnrip/mode/RasterEncoding.h"
#include <vector>

namespace prnrip {
/**
 * @brief 一个有效 raw 码及其名义响应
 * @note response 为归一化的设备请求量，不能直接当作布面明度。
 *       code 用较宽整数接收配置，再校验范围，避免先截断到 uint8_t 后掩盖错误。
 */
struct DeviceLevel {
    std::uint32_t code = 0; ///< 文件中的原始码；不同档位不得重码
    float response = 0; ///< 同一物理/名义定义域中的响应，按响应从低到高排列
};
using DeviceLevels = std::vector<DeviceLevel>;

/**
 * @brief 校验有效档位是否能装入文件编码，响应是否适合连续请求选码
 * @param encoding 编码容量；逻辑模型支持 1/2/3/4/8 位。
 * @param levels 至少两档，code 唯一且不越界；response 有限、严格递增，覆盖端点 0 和 1。
 * @throws std::invalid_argument 任何约定不成立时抛出。
 * @note 不要求用满编码槽，也不要求 code 随响应递增。缩小请求上限通过上游曲线表达。
 */
void validateDeviceLevels(RasterEncoding encoding, const DeviceLevels& levels);

/**
 * @brief 创建“全部码有效且响应等距”的软件参考档位
 * @param encoding 已知逻辑位深，返回 2^bitsPerSample 个档位。
 * @return code 为 0～最大码，response 为 code/最大码的独立配置。
 * @note 这只是默认软件模型，真实滴量/响应应由模式数据提供。
 */
DeviceLevels uniformDeviceLevels(RasterEncoding encoding);
}
