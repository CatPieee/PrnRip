#pragma once
#include "prnrip/mode/DeviceLevels.h"
#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>

namespace prnrip {

/**
 * @brief 按有效响应表，用固定 Bayer 8×8 阈值选择相邻两个响应档位
 * @param tone 非空二维 CV_32FC1，有限值 0～1，支持带行跨度的 ROI。
 * @param encoding raw 码的编码容量，独立于有效档位数。
 * @param levels 按响应递增的有效码表，满足 validateDeviceLevels 契约。
 * @param origin 当前区域在完整目标网格中的非负原点；分块时保持全局相位。
 * @return 新的同尺寸 CV_8UC1，元素只取 levels 中的合法 raw 码，输入保持不变。
 * @throws std::invalid_argument 输入、编码、档位或原点非法时抛出。
 * @note 各点独立，准备/校验在循环外完成，保留未来批量设备后端的计算边界。
 *       逻辑选码可描述 3/4/8 位；文件模式及打包器是否支持须在输出边界另行检查。
 */
cv::Mat orderedGray(const cv::Mat& tone, RasterEncoding encoding,
                    const DeviceLevels& levels, cv::Point origin = {0, 0});

/**
 * @brief 按响应距离选择最近有效档位，等距时选择较高响应
 * @param tone 非空二维 CV_32FC1，有限归一化请求 0～1。
 * @param encoding 文件编码容量。
 * @param levels 满足 validateDeviceLevels 的有效码/响应表。
 * @return 新的 CV_8UC1 raw 码图；不执行空间抖动。
 * @throws std::invalid_argument 输入、编码或有效档位非法时抛出。
 */
cv::Mat quantizeNearest(const cv::Mat& tone, RasterEncoding encoding, const DeviceLevels& levels);

/**
 * @brief orderedGray2 用固定 8×8 Bayer 阈值表将连续请求转成四级设备码
 * @param tone 非空二维 CV_32FC1，值须有限且处于 0～1，支持带行跨度的 ROI。
 * @param origin 当前矩阵左上角在完整设备网格中的坐标，两个值须非负。
 *               整图使用默认 (0,0)，分带或分块时传入全局位置以保持网屏相位。
 * @return 同尺寸 CV_8UC1，每个元素为 raw 码 0～3。
 * @throws std::invalid_argument 输入类型、值域或原点非法时抛出。
 * @note 名义档位按 0、1/3、2/3、1。每点先找相邻档位，再按高档所需比例和该位置阈值选码。
 *       同一输入和全局坐标得到确定结果，连续阶调与平均值的含义见 docs/gray-pipeline.md。
 */
cv::Mat orderedGray2(const cv::Mat& tone, cv::Point origin = {0, 0});

} // namespace prnrip
