// 灰度作业命令：菜单和脚本共用本入口，RIP 算法仍在 prnrip_core 中。
#include "Commands.h"
#include "prnrip/image/ImageReader.h"
#include "prnrip/Rip.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "ToneCurveFile.h"
#include "GeometryOptions.h"

#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <locale>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace {
constexpr auto usage =
    "PrnRip MODE INPUT OUTPUT.prn --dpi-x N --dpi-y N --polarity direct|reverse\n"
    "                 [--width-mm W --height-mm H]\n"
    "                 [--halftone legacy|ordered8x8] [--tone-curve CURVE.csv]\n"
    "MODE: s01-gray2 (2bpp) or gray1 (1bpp software-reference, device compatibility unverified).\n"
    "Input: 8-bit grayscale PNG/BMP/TIFF/JPEG. Output: new single-channel PRN.\n"
    "Without physical dimensions, the input pixel grid is used.\n"
    "Both dimensions specify a target rectangle; pixels are rounded to the nearest device grid.\n"
    "direct maps gray 0 to the lowest response; reverse maps it to the highest response.\n"
    "legacy rounds the resampled gray to 8 bits, then quantizes. Tone curves require ordered8x8.\n";

/**
 * @brief 把 CLI 的 DPI 文本解析成正数 uint32
 * @param text 完整的参数值，例如 "600"，须全部字符都能被解析。
 * @return 可写入 PRN 头的 DPI。
 * @throws std::invalid_argument 值为零、负数、带多余字符或超出范围时抛出。
 */
std::uint32_t parseDpi(std::string_view text)
{
    std::uint32_t value = 0;
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || value == 0)
        throw std::invalid_argument("DPI must be a positive uint32");
    return value;
}

// 与彩色命令共用毫米解析，避免两种菜单接受不同的单位文本或小数点。
using prnrip_cli::parseMillimeters;

/**
 * @brief 读取必填输出选项、可选毫米宽高、加网方法和校准曲线文件
 * @param argc 参数数量，runGrayCommand 已确认从 argv[4] 起每个选项都有一个值。
 * @param argv argv[2]/[3] 为输入/输出路径，argv[4] 起按“选项、值”排列，顺序可变。
 * @return 填入输出模式、DPI、极性、可选物理尺寸与阶调设置的作业。
 * @throws std::invalid_argument 必填项缺失、选项未知/重复、毫米宽高未成对提供或值非法时抛出。
 */
prnrip::RipJob parseJob(int argc, char** argv)
{
    prnrip::RipJob job{};
    job.mode = std::string_view(argv[1]) == "gray1"
        ? prnrip::PrintMode::gray1 : prnrip::PrintMode::s01Gray2;
    std::optional<prnrip::Polarity> polarity;
    std::optional<double> widthMm, heightMm;
    std::optional<prnrip::HalftoneMethod> halftone;
    std::optional<std::filesystem::path> curveFile;
    for (int i = 4; i < argc; i += 2) {
        const std::string_view key(argv[i]), value(argv[i + 1]);
        if (key == "--dpi-x" && !job.dpiX) job.dpiX = parseDpi(value);
        else if (key == "--dpi-y" && !job.dpiY) job.dpiY = parseDpi(value);
        else if (key == "--width-mm" && !widthMm) widthMm = parseMillimeters(value);
        else if (key == "--height-mm" && !heightMm) heightMm = parseMillimeters(value);
        else if (key == "--tone-curve" && !curveFile) curveFile = std::filesystem::path(value);
        else if (key == "--halftone" && !halftone) {
            if (value == "legacy") halftone = prnrip::HalftoneMethod::legacy;
            else if (value == "ordered8x8") halftone = prnrip::HalftoneMethod::ordered8x8;
            else throw std::invalid_argument("Halftone must be legacy or ordered8x8");
        }
        else if (key == "--polarity" && !polarity) {
            if (value == "direct") polarity = prnrip::Polarity::direct;
            else if (value == "reverse") polarity = prnrip::Polarity::reverse;
            else throw std::invalid_argument("Polarity must be direct or reverse");
        } else throw std::invalid_argument("Unknown or repeated option: " + std::string(key));
    }
    if (!job.dpiX || !job.dpiY || !polarity)
        throw std::invalid_argument("Both DPI values and polarity are required");
    if (widthMm.has_value() != heightMm.has_value())
        throw std::invalid_argument("Provide both --width-mm and --height-mm");
    if (widthMm) job.physicalSize = prnrip::PhysicalSize{*widthMm, *heightMm};
    job.polarity = *polarity;
    if (halftone) job.tone.halftone = *halftone;
    if (curveFile) job.tone.curve = readToneCurveFile(*curveFile);
    return job;
}
} // namespace

/**
 * @brief 灰度命令处理器，完整命令格式见 usage 或执行 prnrip --help
 * @param argc 参数数量，包含程序名。
 * @param argv 参数字符串数组。
 * @return 0 表示成功；2 表示命令形式错误；1 表示参数、读图或 RIP 执行失败。
 */
int runGrayCommand(int argc, char** argv)
{
    // 1. 先处理帮助和命令布局，确保 parseJob 中每个选项后都有值可读。
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << usage;
        return 0;
    }
    if (argc < 4 || (std::string_view(argv[1]) != "s01-gray2" && std::string_view(argv[1]) != "gray1")
        || (argc - 4) % 2 != 0) {
        std::cerr << usage;
        return 2;
    }
    try {
        // 2. 读入作业和源图，通过与核心相同的计算入口解析目标网格。
        const auto job = parseJob(argc, argv);
        const auto& mode = prnrip::printModeSpec(job.mode);
        const auto source = prnrip::readImage(argv[2]);
        const auto target = prnrip::resolveDeviceSize(source.pixels.size(), job);
        std::cout << std::setprecision(10);
        // 3. 源 DPI 便于追溯图像信息，输出 DPI 和毫米尺寸由作业决定。
        if (source.metadata.dpiX || source.metadata.dpiY) {
            std::cout << "Source DPI (normalized axes): ";
            if (source.metadata.dpiX) std::cout << *source.metadata.dpiX;
            else std::cout << "unknown";
            std::cout << " x ";
            if (source.metadata.dpiY) std::cout << *source.metadata.dpiY;
            else std::cout << "unknown";
            std::cout << "; output DPI from job: " << job.dpiX << " x " << job.dpiY << '\n';
        }
        if (!source.metadata.iccProfile.empty())
            std::cout << "Embedded ICC: " << source.metadata.iccProfile.size()
                      << " bytes preserved; grayscale modes use raw gray samples\n";
        std::cout << "Mode: " << argv[1];
        if (job.mode == prnrip::PrintMode::gray1)
            std::cout << " (software-reference; device compatibility unverified)";
        std::cout << ", effective levels: " << mode.levels.size() << '\n';
        std::cout << "Halftone: "
                  << (job.tone.halftone == prnrip::HalftoneMethod::legacy ? "legacy" : "ordered8x8")
                  << ", tone curve points: " << job.tone.curve.size() << '\n';
        // 4. 按目标网格重采样、执行所选阶调处理并写出，再报告最终尺寸。
        prnrip::writePrn(source, job, argv[3]);
        std::cout << target.width << " x " << target.height << ", "
                  << target.width * 25.4 / job.dpiX << " x "
                  << target.height * 25.4 / job.dpiY << " mm, 1 channel, " << mode.encoding.bitsPerSample << "bpp -> "
                  << argv[3] << '\n';
        return 0;
    // 异常在命令行边界转成诊断和退出码，便于脚本自动判断作业是否完成。
    } catch (const std::exception& error) {
        std::cerr << "PrnRip: " << error.what() << '\n';
        return 1;
    }
}
