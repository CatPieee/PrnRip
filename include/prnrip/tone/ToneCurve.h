#pragma once
#include <opencv2/core/mat.hpp>
#include <vector>

namespace prnrip {

/// 校准曲线的一个控制点。input/output 都是归一化的名义请求，范围 0～1。
struct TonePoint {
    float input = 0;  ///< 校准前请求，控制点须从 0 严格递增到 1
    float output = 0; ///< 校准后请求，须单调不减，可用平台段或低于 1 的末值限制输出
};

/**
 * @brief validateToneCurve 校验一条分段线性曲线的定义
 * @param points 空 vector 表示恒等曲线。非空时至少两个点，输入轴须覆盖 0～1，
 *               输入严格递增，输出单调不减；所有数值须有限且位于 0～1。
 * @throws std::invalid_argument 曲线不满足上述约定时抛出。
 * @note 这里校验软件数据。曲线与实际墨水、织物、网屏的关系须通过测量建立。
 */
void validateToneCurve(const std::vector<TonePoint>& points);

/**
 * @brief applyToneCurve 对连续请求逐点做分段线性校准
 * @param tone 非空二维 CV_32FC1，像素为有限的 0～1，支持带行跨度的 ROI。
 * @param points 控制点，要求同 validateToneCurve。
 * @return 同尺寸 CV_32FC1。空曲线时共享输入像素，非空曲线时分配新矩阵。
 * @throws std::invalid_argument 像素类型、范围或曲线定义非法时抛出。
 * @note 先按输入值定位左右控制点，再线性插值，保持连续请求到加网前的精度。
 */
cv::Mat applyToneCurve(const cv::Mat& tone, const std::vector<TonePoint>& points);

} // namespace prnrip
