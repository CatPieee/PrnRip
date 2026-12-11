#pragma once
#include "prnrip/tone/ToneCurve.h"

namespace prnrip {

/// 单通道设备码的生成方法，与 CLI 的 --halftone 参数对应。
enum class HalftoneMethod {
    legacy,     ///< 回到 8 位灰度后按最近响应选码；默认 S01 保留原整数四级公式
    ordered8x8  ///< 连续请求经过可选曲线，再用 8×8 Bayer 阈值表分配相邻两个有效响应档位
};

/**
 * @brief 单通道阶调处理参数
 *
 * 有效档位独立于本设置，由 RipJob 的模式默认表或 levels 覆盖表提供。
 * 默认 2bpp 为 0、1/3、2/3、1，默认 1bpp 为 0、1，均为软件名义响应。
 * curve 的方向是“目标请求 → 此网屏下的设备请求”，实际曲线应与打印模式配套测量。
 */
struct ToneSettings {
    HalftoneMethod halftone = HalftoneMethod::legacy; ///< 默认走已验收的首版路径
    std::vector<TonePoint> curve{}; ///< 空值为恒等映射，配置曲线时须选择 ordered8x8
};

} // namespace prnrip
