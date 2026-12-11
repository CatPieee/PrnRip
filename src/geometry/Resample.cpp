// 灰度与连续墨路共用轴向浮点滤波，离散量化/加网均在几何之后进行。
#include "Resample.h"
#include <opencv2/imgproc.hpp>

cv::Mat prnrip::resampleGray32(const cv::Mat& gray, cv::Size targetSize)
{
    // 1. 提升为浮点，两轴之间和返回时都保留小数灰度。
    cv::Mat work;
    gray.convertTo(work, CV_32FC1);

    work = detail::resampleFloat32(work, targetSize);
    cv::max(work, 0, work);
    cv::min(work, 255, work);
    return work;
}

cv::Mat prnrip::detail::resampleFloat32(const cv::Mat& source, cv::Size targetSize)
{
    cv::Mat work = source;
    // 两轴分别选择滤波。横向缩小时做面积平均，横向放大时做中心对齐的线性插值。
    // 同一作业可能一轴缩小、另一轴放大，分别处理能让缩小轴继续获得抗混叠滤波。
    if (source.cols != targetSize.width) {
        cv::Mat horizontal;
        const int filter = targetSize.width < source.cols ? cv::INTER_AREA : cv::INTER_LINEAR;
        cv::resize(work, horizontal, {targetSize.width, work.rows}, 0, 0, filter);
        work = horizontal;
    }
    if (source.rows != targetSize.height) {
        cv::Mat vertical;
        const int filter = targetSize.height < source.rows ? cv::INTER_AREA : cv::INTER_LINEAR;
        cv::resize(work, vertical, targetSize, 0, 0, filter);
        work = vertical;
    }

    return work;
}

cv::Mat prnrip::resampleGray8(const cv::Mat& gray, cv::Size targetSize)
{
    if (gray.size() == targetSize) return gray;
    const cv::Mat work = resampleGray32(gray, targetSize);
    // 首版整数路径在重采样后统一舍入，复用同一套几何滤波并保留原有量化约定。
    cv::Mat result;
    work.convertTo(result, CV_8UC1);
    return result;
}
