// 输入测试的探针，直接观察解码结果，帮助区分读图错误与量化错误。
#include "prnrip/image/ImageReader.h"
#include <iomanip>
#include <iostream>

/**
 * @brief 测试用的解码观测入口，由 input_acceptance.py 调用
 * @param argc 要求为 2，包含程序名和输入图路径。
 * @param argv argv[1] 是输入图路径。
 * @return 0 为解码成功，1 为读取失败，2 为参数数量错误。
 * @note 输出依次为宽、高、原方向、源 dpiX、源 dpiY、ICC 十六进制、像素十六进制。
 *       可选元数据为空时输出 "-"；只对小型测试图输出全部像素。
 */
int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    try {
        const auto source = prnrip::readImage(argv[1]);
        std::cout << source.pixels.cols << ' ' << source.pixels.rows << ' '
                  << static_cast<int>(source.metadata.originalOrientation) << ' ';
        if (source.metadata.dpiX) std::cout << *source.metadata.dpiX;
        else std::cout << '-';
        std::cout << ' ';
        if (source.metadata.dpiY) std::cout << *source.metadata.dpiY;
        else std::cout << '-';
        std::cout << ' ';
        // 以下字节逐个输出两位十六进制，Python 可还原成 bytes 做精确比较。
        std::cout << std::hex << std::setfill('0');
        if (source.metadata.iccProfile.empty()) std::cout << '-';
        for (auto value : source.metadata.iccProfile)
            std::cout << std::setw(2) << static_cast<unsigned>(value);
        std::cout << ' ';
        for (int y = 0; y < source.pixels.rows; ++y)
            for (int x = 0; x < source.pixels.cols; ++x)
                std::cout << std::setw(2) << static_cast<unsigned>(source.pixels.at<unsigned char>(y, x));
        std::cout << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
