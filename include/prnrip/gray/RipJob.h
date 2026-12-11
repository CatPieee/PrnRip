#pragma once
#include "prnrip/mode/PrintMode.h"
#include "prnrip/tone/ToneSettings.h"
#include "prnrip/geometry/GeometrySettings.h"
#include <cstdint>
#include <optional>

namespace prnrip {

/// 源灰度映射到设备码的方向，名称与 CLI 的 --polarity 参数一致。
enum class Polarity {
    direct, ///< 灰度由低响应映射到高响应；具体 raw 码由有效档位表定义
    reverse ///< 先算 255-gray，再沿同一响应表选码
};

/**
 * @brief 一次 RIP 作业的输出设置
 *
 * dpiX/dpiY 的单位为每英寸的设备格数，两个值都必须大于零。
 * 未指定 physicalSize 时沿用源图的像素宽高；指定后先重采样到计算出的设备网格。
 * 例如宽 600 格、横向 600 DPI，对应 25.4 mm 的打印宽度。
 *
 * @note 构造后须显式设置 DPI。polarity 指定数字映射方向，
 *       对应的实机深浅含义需按设备与墨水确认。
 *       levels 可只启用部分码，或为码提供非等距响应；按响应排序而不是按 raw 数值排序。
 *       该表不会改变 mode 的文件位深，合法性在生成码图和发布文件之前检查。
 */
struct RipJob {
    PrintMode mode = PrintMode::s01Gray2; ///< 当前使用的头布局、通道及位深模式
    std::uint32_t dpiX = 0; ///< 横向输出 DPI，0 表示尚未配置
    std::uint32_t dpiY = 0; ///< 纵向输出 DPI，0 表示尚未配置
    Polarity polarity = Polarity::direct; ///< 灰度请求沿有效响应表的映射方向
    std::optional<PhysicalSize> physicalSize{}; ///< 目标毫米宽高，空值表示输入已在设备网格上
    ToneSettings tone{}; ///< 连续阶调与选码方法，默认使用首版整数基线
    std::optional<DeviceLevels> levels{}; ///< 覆盖模式默认有效档位；空值用默认表，空表视为配置错误
};

} // namespace prnrip
