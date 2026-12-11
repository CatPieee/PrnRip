#pragma once
#include "prnrip/color/ColorSettings.h"
#include "prnrip/image/ContinuousInkImage.h"
#include "prnrip/image/SourceImage.h"
#include <memory>

namespace prnrip {
/**
 * @brief 准备一次 ICC 变换，多次同步转换 RGB8 条带
 * @note 构造时复制必要 profile；不借用 sourceMetadata 或 settings 的内存。
 *       单上下文不支持并发调用，多工作线程各持自己的实例。公共头不暴露 lcms2。
 */
class ColorSeparator {
public:
    ColorSeparator(const SourceMetadata& sourceMetadata, const ColorSettings& settings);
    ~ColorSeparator();
    ColorSeparator(ColorSeparator&&) noexcept;
    ColorSeparator& operator=(ColorSeparator&&) noexcept;
    ColorSeparator(const ColorSeparator&) = delete;
    ColorSeparator& operator=(const ColorSeparator&) = delete;

    /**
     * @param rgb8 非空二维 CV_8UC3，按 R/G/B 排列，允许 ROI 行跨度。返回前不可修改输入。
     * @param origin 本条带在完整源网格的非负原点。
     * @param fullSize 正数完整网格大小，必须能容纳本区域；当前不重采样。
     * @return 四路新分配的 C/M/Y/K 连续请求平面，不与输入共享像素。
     * @throws std::exception 类型、坐标或 ICC 转换不合法时抛出。
     */
    ContinuousInkImage convertBand(const cv::Mat& rgb8, cv::Point origin, cv::Size fullSize);
    SourceProfileOrigin sourceProfileOrigin() const;
    const IccProfileData& sourceProfile() const; ///< 选中的只读源 profile，引用不长于上下文生命周期
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

/// 整图便利入口。仅接受 rgb/CV_8UC3，委托同一条带方法，保持源图尺寸。
ContinuousInkImage separateRgbToCmyk(const SourceImage& source, const ColorSettings& settings);
}
