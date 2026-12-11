#include "prn_core/PrnReader.h"
#include <opencv2/imgcodecs.hpp>

#include <algorithm>
#include <iostream>
#include <string_view>

/**
 * @brief 将 PRN 解包，并按源灰度逐点核对预期设备码
 *
 * 命令为 prnrip_readback SOURCE_IMAGE OUTPUT.prn direct|reverse。
 * 返回 0 表示所有点相同，1 表示图像/文件/码值校验失败，2 表示参数错误。
 * 源图须可被 OpenCV 读成 CV_8UC1，且与 PRN 具有相同的网格和方向。
 * TIFF 方向和黑白定义的独立归一化测试由 input_acceptance.py 的探针负责。
 */
int main(int argc, char** argv)
{
    if (argc != 4) return 2;
    const std::string_view polarity(argv[3]);
    if (polarity != "direct" && polarity != "reverse") return 2;
    const cv::Mat image = cv::imread(argv[1], cv::IMREAD_UNCHANGED);
    if (image.empty() || image.type() != CV_8UC1) return 1;

    prn::PrnReader reader;
    prn::PrnStatus status;
    if (!reader.open(argv[2], 2, status)) {
        std::cerr << status.message << '\n';
        return 1;
    }
    const auto& header = reader.header();
    if (header.colors != 1 || header.width != static_cast<unsigned>(image.cols)
        || header.height != static_cast<unsigned>(image.rows)) return 1;

    // 按 256 行读回，真实大图也能只保留一小带的解包结果。
    for (int y = 0; y < image.rows;) {
        const int rows = std::min(256, image.rows - y);
        std::vector<cv::Mat> planes;
        if (!reader.readBand(y, rows, planes, status)) {
            std::cerr << status.message << '\n';
            return 1;
        }
        for (int dy = 0; dy < rows; ++dy) {
            const auto* gray = image.ptr<unsigned char>(y + dy);
            const auto* raw = planes.at(0).ptr<unsigned char>(dy);
            for (int x = 0; x < image.cols; ++x) {
                const int v = polarity == "reverse" ? 255 - gray[x] : gray[x];
                // 用规格中的三个区间边界计算预期值，避免复制生产量化公式后两边一起出错。
                if (raw[x] != (v >= 43) + (v >= 128) + (v >= 213)) {
                    std::cerr << "Code mismatch at " << x << ", " << y + dy << '\n';
                    return 1;
                }
            }
        }
        y += rows;
    }
    std::cout << header.width << " x " << header.height << ", all codes verified\n";
}
