#pragma once
#include "prnrip/mode/DeviceLevels.h"
#include <cstdint>
#include <string>
#include <vector>

namespace prnrip {

/// 一个逻辑墨色及其有效码/响应。名称严格匹配，不由在 vector 中的位置决定含义。
struct ModeInk {
    std::string id;
    DeviceLevels levels; ///< 使用同一模式的编码容量；响应为名义请求，不代表实测滴量
};

/**
 * @brief 把一个逻辑墨色绑定到 PRN 文件的一路输出槽位
 * @note slot 是文件行内的通道序号，从 0 连续编号，不是板卡端口或喷头编号。
 *       当前仅描述一对一排列；不负责拆墨、混墨、复制墨路或补零。
 */
struct OutputChannelBinding {
    std::uint32_t slot = 0;
    std::string inkId;
};

/**
 * @brief 打印方案的栅格模式定义，只保存可独立校验的数值和名称
 * @note inks 是逻辑墨色集合；outputChannels 的 slot 决定文件顺序，两个 vector 均不要求排序。
 *       revision 是模式配置修订号，不是文件格式版本或将来配置文件的 schema 版本。
 *       定义校验通过不证明 ICC 能生成这些墨色，也不证明 Writer 或实际设备支持此组合。
 *       本类型拥有全部字符串/档位，不持有图像、ICC、设备或执行后端资源。
 */
struct RasterModeDefinition {
    std::string id; ///< 非空、稳定的模式标识
    std::uint32_t revision = 0; ///< 须显式指定正数；默认对象尚未配置完整
    RasterEncoding encoding{}; ///< 所有输出槽位统一的文件编码容量
    std::vector<ModeInk> inks;
    std::vector<OutputChannelBinding> outputChannels;
};

/**
 * @brief 校验完整的模式定义，不修改或规范化调用方数据
 * @param mode 非空 ID、正数修订号、合法编码、非空且名称唯一的墨组和有效档位。
 *             每个墨色必须绑定一次，slot 必须恰好覆盖 0..N-1；N 不超过 uint32 容量。
 * @throws std::invalid_argument 任一结构、编码、档位或绑定约定不满足时抛出。
 * @note 逻辑模型支持 1/2/3/4/8 位；执行能力由具体计算/格式入口另行检查。
 */
void validateRasterModeDefinition(const RasterModeDefinition& mode);

/**
 * @brief 创建当前四墨软件参考模式的独立配置值
 * @return cmyk2-reference / revision 1，C/M/Y/K、2bpp，raw 0/1/2/3 对应名义响应 0/1⁄3/2⁄3/1。
 * @note 与既有 CMYK 默认值相同，作为 PreparedCmykMode 的默认来源；不代表生产设备模式。
 */
RasterModeDefinition cmyk2ReferenceMode();

} // namespace prnrip
