// 连续请求的输入边界：先确认灰度的数值含义，再归一化和应用方向。
#include "prnrip/tone/GrayTone.h"
#include <opencv2/core.hpp>
#include <cmath>
#include <stdexcept>

cv::Mat prnrip::grayToTone(const cv::Mat& gray, Polarity polarity)
{
    // 1. 灰度输入支持原始 8 位样本和重采样保留的小数灰度。
    if (gray.empty() || gray.dims != 2 || (gray.type() != CV_8UC1 && gray.type() != CV_32FC1))
        throw std::invalid_argument("Expected CV_8UC1 or CV_32FC1 grayscale input");
    if (gray.type() == CV_32FC1 &&
        !cv::checkRange(gray, true, nullptr, 0, std::nextafter(255.0f, 256.0f)))
        throw std::invalid_argument("Gray values must be finite and within 0..255");
    if (polarity != Polarity::direct && polarity != Polarity::reverse)
        throw std::invalid_argument("Unsupported gray polarity");

    // 2. 归一化后的单位是名义请求。反向时在归一化域取 1-u，端点仍精确落在 0 和 1。
    cv::Mat tone;
    gray.convertTo(tone, CV_32FC1, 1.0/255.0);
    if (polarity == Polarity::reverse) cv::subtract(cv::Scalar::all(1), tone, tone);
    return tone;
}
