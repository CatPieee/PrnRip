// 连续阶调与加网的内存接口验收。用精确值观察浮点链路，并检查 ROI 与全图网屏相位。
#include "prnrip/tone/GrayTone.h"
#include "prnrip/tone/ToneCurve.h"
#include "prnrip/tone/Halftone.h"
#include "prnrip/Rip.h"
#include <opencv2/core.hpp>
#include <cmath>
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <functional>

namespace {
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void rejects(const std::function<void()>& operation)
{
    bool rejected = false;
    try { operation(); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Expected an invalid_argument");
}
}

int main()
{
    try {
        // 外部像素含行末跨度；127.5 必须作为精确的半阶调传到下一阶段。
        float values[2][4] = {{0, 127.5f, 255, -99}, {85, 170, 63.75f, -99}};
        const cv::Mat gray(2, 3, CV_32FC1, values, sizeof(values[0]));
        const auto direct = prnrip::grayToTone(gray, prnrip::Polarity::direct);
        const auto reverse = prnrip::grayToTone(gray, prnrip::Polarity::reverse);
        require(direct.type() == CV_32FC1, "Wrong continuous tone type");
        require(direct.at<float>(0, 1) == 0.5f, "Lost fractional tone");
        require(reverse.at<float>(0, 0) == 1 && reverse.at<float>(0, 2) == 0, "Wrong polarity");
        require(values[0][1] == 127.5f && values[0][3] == -99, "Modified source memory");

        const std::vector<prnrip::TonePoint> curve{{0, 0}, {0.5f, 0.25f}, {1, 1}};
        const auto calibrated = prnrip::applyToneCurve(direct, curve);
        require(calibrated.at<float>(0, 1) == 0.25f, "Curve interpolation differs");
        require(calibrated.at<float>(0, 0) == 0 && calibrated.at<float>(0, 2) == 1, "Wrong endpoints");
        const auto identity = prnrip::applyToneCurve(direct, {});
        require(cv::norm(identity, direct, cv::NORM_INF) == 0, "Identity curve changed values");
        const auto plateau = prnrip::applyToneCurve(direct, {{0, 0}, {0.5f, 0}, {1, 0.8f}});
        require(plateau.at<float>(0, 1) == 0 && plateau.at<float>(0, 2) == 0.8f,
                "Plateau or capped curve differs");

        const cv::Mat half(8, 8, CV_32FC1, cv::Scalar(0.5));
        const auto codes = prnrip::orderedGray2(half);
        require(cv::countNonZero(codes == 1) == 32 && cv::countNonZero(codes == 2) == 32,
                "Half tone must use equal adjacent levels");
        for (float value : {0.0f, 1.0f/3, 2.0f/3, 1.0f}) {
            const auto plane = prnrip::orderedGray2(cv::Mat(8, 8, CV_32FC1, cv::Scalar(value)));
            require(cv::countNonZero(plane != std::round(value*3)) == 0, "Exact level differs");
        }

        // 用不与八行周期对齐的分带、横向分块，检查全局原点能否保持相同网屏。
        cv::Mat tone(19, 21, CV_32FC1);
        for (int y = 0; y < tone.rows; ++y)
            for (int x = 0; x < tone.cols; ++x) tone.at<float>(y, x) = ((y*21+x)%101)/100.0f;
        const cv::Point origin{5, 11};
        const auto full = prnrip::orderedGray2(tone, origin);
        for (int bandRows : {1, 3, 7, 16}) {
            for (int y = 0; y < tone.rows; y += bandRows) {
                const int end = std::min(y+bandRows, tone.rows);
                const auto band = prnrip::orderedGray2(tone.rowRange(y, end), {origin.x, origin.y+y});
                require(cv::norm(band, full.rowRange(y, end), cv::NORM_INF) == 0, "Band phase differs");
            }
        }
        const auto tile = prnrip::orderedGray2(tone(cv::Rect(3, 2, 7, 9)), {origin.x+3, origin.y+2});
        require(cv::norm(tile, full(cv::Rect(3, 2, 7, 9)), cv::NORM_INF) == 0, "ROI phase differs");
        const auto largeOrigin = prnrip::orderedGray2(half, {std::numeric_limits<int>::max(),
                                                           std::numeric_limits<int>::max()});
        require(cv::norm(largeOrigin, prnrip::orderedGray2(half, {7, 7}), cv::NORM_INF) == 0,
                "Global origin overflow");

        // 非法曲线和异常浮点值必须在产生设备码之前报错。
        for (const auto& points : std::vector<std::vector<prnrip::TonePoint>>{
                 {{0, 0}}, {{0.1f, 0}, {1, 1}}, {{0, 0}, {0.9f, 1}},
                 {{0, 0}, {0.5f, 0.5f}, {0.5f, 0.8f}, {1, 1}},
                 {{0, 1}, {1, 0}}, {{0, -1}, {1, 1}},
                 {{0, 0}, {1, std::numeric_limits<float>::quiet_NaN()}}}) {
            rejects([&] { prnrip::applyToneCurve(direct, points); });
        }
        for (float value : {-0.01f, 1.01f, std::numeric_limits<float>::infinity(),
                            std::numeric_limits<float>::quiet_NaN()}) {
            const cv::Mat invalid(1, 1, CV_32FC1, cv::Scalar(value));
            rejects([&] { prnrip::orderedGray2(invalid); });
            rejects([&] { prnrip::applyToneCurve(invalid, {}); });
        }
        rejects([&] { prnrip::orderedGray2(half, {-1, 0}); });
        rejects([&] { prnrip::grayToTone(cv::Mat(1, 1, CV_32FC1, cv::Scalar(256)), prnrip::Polarity::direct); });
        rejects([&] { prnrip::orderedGray2(cv::Mat(1, 1, CV_8UC1)); });
        std::cout << "Continuous values, curves, exact levels, phase and invalid input verified\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
