#pragma once
#include "prnrip/mode/RasterMode.h"
#include <cstddef>
#include <string>
#include <vector>

namespace prnrip {

/**
 * @brief 按名称编译 outputSlot → sourceIndex 的一对一映射，只处理元数据
 * @param sourceInkIds 调用方平面的当前存放顺序；名称须唯一，且与 mode 的逻辑墨色集合完全相同。
 * @param mode 输出模式；函数内部始终校验完整定义，不要求调用方先调用 validate。
 * @return 长度为 N 的独立索引表，result[slot] 是该槽位应读取的源平面下标。
 *         例如源 CMYK、目标 KCMY，返回 {3,0,1,2}。
 * @throws std::invalid_argument 模式非法、源名称为空/重复，或源墨组不完整匹配时抛出。
 * @note 严格区分大小写，不猜别名、不丢弃额外墨色、不补缺失通道，也不读取或修改像素。
 *       返回表只适用于本次 sourceInkIds 顺序；若平面重排，须重新准备映射。
 *       可在作业准备时编译一次供多个条带使用，运行期间保持源顺序和模式快照不变。
 */
std::vector<std::size_t> resolveOutputChannelMap(
    const std::vector<std::string>& sourceInkIds,
    const RasterModeDefinition& mode);

} // namespace prnrip
