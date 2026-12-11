#pragma once
#include "prnrip/CmykRip.h"
#include <cstddef>
#include <string>

namespace prnrip {
/**
 * @brief 准备一次四墨执行配置：有效模式、按逻辑墨色的曲线/档位和输出槽位索引
 * @param job 读取 rasterMode 与 channels；DPI/毫米尺寸由几何和写出入口另行校验。
 * @throws std::invalid_argument 模式不合法、不是四墨/2bpp、曲线非法或档位配置冲突。
 * @note 复制全部必要配置，构造后只读，不借用 job 的内存。旧作业未提供模式时，levels
 *       覆盖合并到有效模式；提供显式模式时，覆盖须与模式相同，否则拒绝冲突。
 *       目前固定 ordered8x8/Hoson48，不因为逻辑模式可描述其他位深就接受其执行。
 *       不持有图像、CMM、文件或 CUDA 资源；可准备一次供多个带使用。
 */
class PreparedCmykMode {
public:
    explicit PreparedCmykMode(const CmykRipJob& job);
    const RasterModeDefinition& mode() const noexcept { return mode_; }
    const std::array<CmykChannelSettings,4>& logicalChannels() const noexcept { return channels_; }
    const std::array<std::size_t,4>& sourceIndexByOutputSlot() const noexcept { return indices_; }
    const std::array<std::string,4>& outputInkOrder() const noexcept { return outputOrder_; }
private:
    RasterModeDefinition mode_;
    std::array<CmykChannelSettings,4> channels_;
    std::array<std::size_t,4> indices_{};
    std::array<std::string,4> outputOrder_;
};
}
