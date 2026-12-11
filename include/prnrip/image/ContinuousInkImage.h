#pragma once
#include <opencv2/core/mat.hpp>
#include <string>
#include <vector>

namespace prnrip {
struct InkPlane {
    std::string id; ///< 逻辑色料标识，不是板卡序号；当前 ICC/CMYK 加网入口限定 C/M/Y/K
    cv::Mat samples; ///< CV_32FC1，有限值 0～1；复制对象遵循 Mat 共享内存规则
};
/// 连续请求区域。fullSize 是当前阶段的完整网格；重采样前为源网格，之后为设备网格。
/// 同一对象各平面同尺寸，origin 是区域在该完整网格中的原点；几何整图入口要求 origin=0。
struct ContinuousInkImage {
    cv::Size fullSize;
    cv::Point origin;
    std::vector<InkPlane> planes;
};
}
