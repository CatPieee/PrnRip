// 栅格模式只描述编码、名义响应和输出槽位；生产能力留给具体执行入口确认。
#include "prnrip/mode/RasterMode.h"
#include <limits>
#include <set>
#include <stdexcept>

void prnrip::validateRasterModeDefinition(const RasterModeDefinition& mode)
{
    // 1. 先校验标识、编码与集合大小，不按未经检查的 slot 分配内存或访问数组。
    if (mode.id.empty() || mode.revision == 0)
        throw std::invalid_argument("Raster mode requires a nonempty ID and positive revision");
    validateRasterEncoding(mode.encoding);
    const auto count = mode.inks.size();
    if (count == 0 || count > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("Raster mode requires 1..UINT32_MAX logical inks");
    if (mode.outputChannels.size() != count)
        throw std::invalid_argument("Output channel count must match the logical ink count");

    // 2. 档位跟随墨色名。沿用已有编码/响应校验，不自行改成等距表或重排 raw 码。
    std::set<std::string> inkIds;
    for (const auto& ink : mode.inks) {
        if (ink.id.empty() || !inkIds.insert(ink.id).second)
            throw std::invalid_argument("Logical ink names must be nonempty and unique");
        try {
            validateDeviceLevels(mode.encoding, ink.levels);
        } catch (const std::invalid_argument& error) {
            throw std::invalid_argument("Ink '" + ink.id + "': " + error.what());
        }
    }

    // 3. N 个唯一且在 0..N-1 的 slot 必然覆盖全域；N 个唯一已知墨色也必然全部绑定。
    // 只按已确认的墨色数分配检查表，错误的大 slot 不会变成大分配或越界下标。
    std::vector<bool> usedSlots(count, false);
    std::set<std::string> boundInks;
    for (const auto& binding : mode.outputChannels) {
        if (binding.slot >= count || usedSlots[binding.slot])
            throw std::invalid_argument("Output slots must cover 0..N-1 without duplicates");
        if (inkIds.find(binding.inkId) == inkIds.end())
            throw std::invalid_argument("Output binding references an unknown logical ink: " + binding.inkId);
        if (!boundInks.insert(binding.inkId).second)
            throw std::invalid_argument("Each logical ink must be bound exactly once");
        usedSlots[binding.slot] = true;
    }
}

prnrip::RasterModeDefinition prnrip::cmyk2ReferenceMode()
{
    RasterModeDefinition mode;
    mode.id = "cmyk2-reference";
    mode.revision = 1;
    mode.encoding = {2};
    const auto levels = uniformDeviceLevels(mode.encoding);
    std::uint32_t slot = 0;
    for (const auto* id : {"C", "M", "Y", "K"}) {
        mode.inks.push_back({id, levels});
        mode.outputChannels.push_back({slot++, id});
    }
    return mode;
}
