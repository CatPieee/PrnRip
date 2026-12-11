// 测试辅助程序。接收 OUTPUT.prn 和 direct/reverse，调用首版内存 API。
// acceptance.py 将结果与新 CLI、黄金字节对拍，检查接口兼容性。
#include "prnrip/gray/GrayRip.h"
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 3) return 2;
    // 每行实际有六字节，只有前五字节是图像。末尾 99 用来暴露误把行跨度当宽度的实现。
    unsigned char storage[2][6] = {{0, 85, 170, 255, 85, 99},
                                    {255, 128, 127, 42, 213, 99}};
    // 由外部数组提供像素；sizeof(storage[0]) 显式传入每行跨度，单位字节。
    const cv::Mat gray(2, 5, CV_8UC1, storage, sizeof(storage[0]));
    const auto polarity = std::string_view(argv[2]) == "reverse"
        ? prnrip::Polarity::reverse : prnrip::Polarity::direct;
    prnrip::writeS01Gray2(gray, {600, 1800, polarity}, argv[1]);
}
