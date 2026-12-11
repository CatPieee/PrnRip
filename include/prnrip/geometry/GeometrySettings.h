#pragma once

namespace prnrip {
/**
 * @brief 成品目标矩形，单位为毫米，灰度和彩色共用
 * @note 宽高均须是有限正数。两轴按各自设备 DPI 四舍五入，误差最多半个设备格；
 *       矩形允许非等比缩放。不指定尺寸时保留源像素网格，不自动使用源 DPI。
 */
struct PhysicalSize {
    double widthMm = 0; ///< 图像 x 方向的目标毫米数
    double heightMm = 0; ///< 图像 y 方向的目标毫米数
};
}
