#pragma once
#include "prnrip/mode/DeviceLevels.h"

namespace prnrip {

/**
 * @brief 已实现的打印输出模式
 *
 * s01Gray2 使用已验证 S01 样本对应的 48 字节头布局，单墨路、2bpp。
 * gray1 是 48 字节布局的单通道 1bpp 软件参考模式，尚未确认目标驱动兼容性。
 * 编码容量和默认有效档位由 printModeSpec 分别给出；真实喷墨量由实机确认。
 */
enum class PrintMode { s01Gray2, gray1 };

/// 打印模式的数值描述。文件编码容量与默认档位表是两个独立字段。
struct PrintModeSpec {
    RasterEncoding encoding;
    DeviceLevels levels;
};

/**
 * @brief 取得内置模式的只读默认描述
 * @param mode 当前已落地的 s01Gray2 或软件参考 gray1。
 * @return 进程内存活的只读描述，可跨作业共享；不持有像素或设备资源。
 * @throws std::invalid_argument 未知模式时抛出。
 */
const PrintModeSpec& printModeSpec(PrintMode mode);

} // namespace prnrip
