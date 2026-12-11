// 准备阶段把名称解析成小型索引表，后续执行无需逐行查字符串。
#include "prnrip/mode/ChannelMap.h"
#include <stdexcept>
#include <unordered_map>

std::vector<std::size_t> prnrip::resolveOutputChannelMap(
    const std::vector<std::string>& sourceInkIds,
    const RasterModeDefinition& mode)
{
    // 1. 公共入口自行校验，不能信任外部配置已经被检查过。
    validateRasterModeDefinition(mode);
    if (sourceInkIds.size() != mode.inks.size())
        throw std::invalid_argument("Source ink count must match the raster mode");

    // 2. 下标来自真实源顺序，不来自 inks 或 outputChannels 在 vector 中的位置。
    std::unordered_map<std::string, std::size_t> sourceIndices;
    for (std::size_t i = 0; i < sourceInkIds.size(); ++i) {
        if (sourceInkIds[i].empty() || !sourceIndices.emplace(sourceInkIds[i], i).second)
            throw std::invalid_argument("Source ink names must be nonempty and unique");
    }

    // 3. 两个集合大小相同且源名称唯一，找齐全部已绑定墨色就排除了额外/缺失墨色。
    std::vector<std::size_t> result(mode.outputChannels.size());
    for (const auto& binding : mode.outputChannels) {
        const auto found = sourceIndices.find(binding.inkId);
        if (found == sourceIndices.end())
            throw std::invalid_argument("Source is missing logical ink: " + binding.inkId);
        result[binding.slot] = found->second;
    }
    return result;
}
