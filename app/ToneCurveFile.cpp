// 配置文件读取属于 CLI 层。库调用方可直接把控制点放入 RipJob.tone.curve。
#include "ToneCurveFile.h"
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

std::vector<prnrip::TonePoint> readToneCurveFile(const std::filesystem::path& path)
{
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Could not open tone curve: " + path.string());

    std::vector<prnrip::TonePoint> points;
    std::string line;
    std::size_t number = 0;
    while (std::getline(input, line)) {
        ++number;
        // 1. 去掉行首尾空白，支持空行、整行注释及 Windows 的 CRLF 换行。
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos) continue;
        line.erase(0, first);
        line.erase(line.find_last_not_of(" \t\r")+1);
        if (line.front() == '#') continue;
        if (points.empty() && line == "input,output") continue;

        // 2. 每个数据行恰好两个浮点数，中间用一个逗号分开，行尾只允许空白。
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        prnrip::TonePoint point;
        char separator = 0;
        if (!(row >> point.input >> separator >> point.output) || separator != ',')
            throw std::invalid_argument("Invalid input,output pair at tone curve line " + std::to_string(number));
        row >> std::ws;
        if (!row.eof())
            throw std::invalid_argument("Extra content at tone curve line " + std::to_string(number));
        points.push_back(point);
    }
    if (!input.eof()) throw std::runtime_error("Could not finish reading tone curve");
    if (points.empty()) throw std::invalid_argument("Tone curve file has no control points");
    // 3. 数据范围、顺序和单调性由库接口校验，与直接传入内存控制点使用同一份规则。
    prnrip::validateToneCurve(points);
    return points;
}
