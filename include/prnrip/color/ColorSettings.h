#pragma once
#include <cstdint>
#include <optional>
#include <vector>

namespace prnrip {
/// 拥有 ICC 原始字节。读取成功不表示它适合某种颜色变换，适用性在准备阶段校验。
struct IccProfileData { std::vector<std::uint8_t> bytes; };
enum class RenderingIntent { perceptual, relativeColorimetric, saturation, absoluteColorimetric };
enum class MissingSourceProfile { reject, assumeSrgb };
enum class SourceProfileOrigin { overrideProfile, embedded, assumedSrgb };
/**
 * @brief 连续分色配置，与文件位深、加网及灰度 RipJob 分开
 * @note 优先级为显式覆盖→内嵌→缺失策略。损坏 profile 不会触发缺失回退。
 */
struct ColorSettings {
    std::optional<IccProfileData> sourceOverride;
    MissingSourceProfile missingSource = MissingSourceProfile::reject;
    IccProfileData printerProfile; ///< 必填，支持输出 CMYK 的打印机 profile
    RenderingIntent intent = RenderingIntent::relativeColorimetric;
    bool blackPointCompensation = false;
};
}
