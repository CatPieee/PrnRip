// Reader 独立探针：显式传入文件位深，输出十六进制 raw 码，供 Python 与手写预期比较。
#include "prn_core/PrnReader.h"
#include <algorithm>
#include <charconv>
#include <iomanip>
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    if (argc != 3 && argc != 4) return 2;
    const bool all=argc==4 && std::string_view(argv[3])=="--all-channels";
    if(argc==4 && !all)return 2;
    unsigned bits = 0;
    const std::string_view text(argv[2]);
    const auto parsed = std::from_chars(text.data(), text.data()+text.size(), bits);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data()+text.size()) return 2;
    prn::PrnReader reader;
    prn::PrnStatus status;
    if (!reader.open(argv[1], bits, status)) { std::cerr << status.message; return 1; }
    if (!all && reader.header().colors != 1) return 1;
    for (unsigned y = 0; y < reader.header().height;) {
        const auto count = std::min(7u, reader.header().height-y);
        std::vector<cv::Mat> planes;
        if (!reader.readBand(y, count, planes, status)) return 1;
        for (int row = 0; row < planes[0].rows; ++row)
          for(const auto& plane:planes)
            for (int x = 0; x < plane.cols; ++x)
                std::cout << std::hex << std::setfill('0') << std::setw(2)
                          << unsigned(plane.at<unsigned char>(row,x)) << ' ';
        y += count;
    }
}
