#pragma once
#include "prnrip/color/ColorSettings.h"
#include <filesystem>

namespace prnrip {
/**
 * @brief 有界读取 ICC 原始字节，不在输入层解释颜色标签
 * @param path 已存在的文件，大小须为 128 字节至 64 MiB。
 * @return 独立拥有的字节；内容是否合法由转换上下文检查。
 * @throws std::exception 文件不可读、短读或大小不合法。
 */
IccProfileData readIccProfileFile(const std::filesystem::path& path);
}
