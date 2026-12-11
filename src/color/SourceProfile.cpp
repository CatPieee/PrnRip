#include "SourceProfile.h"
#include "colorcontrol/IccTransform.h"
#include <stdexcept>

/**
 * @brief 按明确优先级选择解释 RGB 像素的源 profile，并返回拥有字节的快照
 * @param metadata 解码器读出的嵌入 ICC；不因文件扩展名猜测颜色空间。
 * @param settings 本次作业的覆盖 profile 与缺失策略。
 * @note 这里只选择来源，真正的 ICC 类型和变换能力由 ColorSeparator 校验。
 *       非空但损坏的内嵌 ICC 仍送去校验，不能当成“缺失”而悄悄使用 sRGB。
 */
prnrip::SelectedSourceProfile prnrip::selectSourceProfile(
    const SourceMetadata& metadata, const ColorSettings& settings)
{
    if (settings.missingSource != MissingSourceProfile::reject &&
        settings.missingSource != MissingSourceProfile::assumeSrgb)
        throw std::invalid_argument("Invalid missing source profile policy");

    // 1. 用户显式指定的源解释优先，不修改图片本身的嵌入元数据。
    if (settings.sourceOverride)
        return {*settings.sourceOverride, SourceProfileOrigin::overrideProfile};
    // 2. 有内嵌就使用内嵌，包括之后应被严格拒绝的损坏 profile。
    if (!metadata.iccProfile.empty())
        return {{metadata.iccProfile}, SourceProfileOrigin::embedded};
    // 3. 只有用户明确同意，才为无 ICC 图像构建 sRGB 解释。
    if (settings.missingSource == MissingSourceProfile::assumeSrgb)
        return {{colorcontrol::makeSrgbProfile()}, SourceProfileOrigin::assumedSrgb};
    throw std::invalid_argument("RGB source ICC missing; specify source ICC or explicitly assume sRGB");
}
