#pragma once
#include <QString>
#include <cstdint>
#include <vector>

/// 读取 profile 自带的描述名称供界面显示；空/损坏/缺少描述均返回明确状态。
/// 不猜测颜色空间，不代替 RIP 的源 ICC 选择与转换适用性检查。
QString describeEmbeddedIcc(const std::vector<std::uint8_t>& bytes);
