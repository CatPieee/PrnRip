#pragma once
#include <opencv2/core.hpp>
#include <cstdint>

namespace prnrip::detail {
// 沿用调用方的 OpenCV 线程配置；小区域串行，独立输出行之间无共享可变状态。
template<class Operation>
void parallelRows(int rows,int columns,const Operation& operation)
{
    if(rows>=8 && std::uint64_t(rows)*columns>=(1u<<18) && cv::getNumThreads()>1)
        cv::parallel_for_(cv::Range(0,rows),operation);
    else operation(cv::Range(0,rows));
}
}
