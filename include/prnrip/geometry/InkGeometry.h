#pragma once
#include "prnrip/image/ContinuousInkImage.h"

namespace prnrip {
/**
 * @brief 在连续墨路请求域重采样整图，执行于 ICC 之后、曲线和加网之前
 * @param source 已覆盖完整网格的墨路平面，origin 必须为零；名称非空且唯一，
 *               平面同尺寸、CV_32FC1、有限 0..1，允许 ROI 行跨度。
 * @param targetSize 正数设备网格；调用方可用 resolveDeviceSize 从毫米和 DPI 换算。
 * @return 新分配的浮点平面，保留名称顺序，fullSize 为目标网格、origin 为零；不修改输入。
 * @throws std::invalid_argument 部分条带、几何、平面或数值非法。
 * @note 缩小按覆盖面积平均，放大按像素中心线性插值、边缘延伸，横轴后纵轴。
 *       颜色空间是 ICC 输出的连续墨量请求，不是线性光 RGB；改变此顺序会改变颜色。
 *       当前仅支持整图。未来条带/GPU 后端须使用全图坐标及真实输入邻域，不能逐带独立 resize。
 */
ContinuousInkImage resampleContinuousInk(const ContinuousInkImage& source, cv::Size targetSize);
}
