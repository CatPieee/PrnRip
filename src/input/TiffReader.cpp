// TIFF 解码。先确认页面与灰度定义，再读取元数据、解码条带并统一方向。
#include "ImageDecoders.h"
#include "AlphaComposite.h"
#include <opencv2/core.hpp>
#include <tiffio.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
// 每个文件独享错误状态，回调只记录信息，由正常的 C++ 控制流抛出异常。
struct TiffErrors {
    bool failed = false;
    char message[512]{};
};

/**
 * @brief 保存 libtiff 的错误并标记本次读取失败
 * @param user 指向 readTiff 栈上的 TiffErrors，生命周期覆盖 TIFF 句柄的使用过程。
 * @param format libtiff 提供的 printf 格式串。
 * @param args 与格式串对应的参数。
 * @return 1，表示本回调已处理错误信息。
 */
int reportError(TIFF*, void* user, const char*, const char* format, va_list args)
{
    auto& errors = *static_cast<TiffErrors*>(user);
    errors.failed = true;
    std::vsnprintf(errors.message, sizeof(errors.message), format, args);
    return 1;
}

/**
 * @brief 按 TIFF 的方向标签将像素转换到左上原点、x 向右、y 向下
 * @param pixels 仍按文件存储顺序排列的二维灰度图。
 * @param orientation TIFF 标准的方向值 1～8。
 * @return 扶正后的矩阵；方向 1 时共享原像素，其他方向生成转换后的像素。
 * @note 方向 5～8 会交换宽高。源 DPI 的换轴在 readTiff 中单独完成。
 */
cv::Mat normalize(const cv::Mat& pixels, std::uint16_t orientation)
{
    cv::Mat result;
    switch (orientation) {
    case ORIENTATION_TOPLEFT: return pixels;
    case ORIENTATION_TOPRIGHT: cv::flip(pixels, result, 1); break;
    case ORIENTATION_BOTRIGHT: cv::flip(pixels, result, -1); break;
    case ORIENTATION_BOTLEFT: cv::flip(pixels, result, 0); break;
    case ORIENTATION_LEFTTOP: cv::transpose(pixels, result); break;
    case ORIENTATION_RIGHTTOP: cv::rotate(pixels, result, cv::ROTATE_90_CLOCKWISE); break;
    case ORIENTATION_RIGHTBOT:
        cv::transpose(pixels, result);
        cv::flip(result, result, -1);
        break;
    case ORIENTATION_LEFTBOT: cv::rotate(pixels, result, cv::ROTATE_90_COUNTERCLOCKWISE); break;
    default: throw std::invalid_argument("Invalid TIFF orientation");
    }
    return result;
}

/**
 * @brief 读取一个方向的源分辨率，换算为每英寸像素数
 * @param input 已打开并定位到第一页的 TIFF 句柄。
 * @param tag TIFFTAG_XRESOLUTION 或 TIFFTAG_YRESOLUTION。
 * @param unit TIFF 的分辨率单位，英寸原值返回，厘米乘 2.54。
 * @return 正数源 DPI；缺少字段、值非法或没有物理单位时返回 std::nullopt。
 */
std::optional<double> resolution(TIFF* input, std::uint32_t tag, std::uint16_t unit)
{
    float value = 0;
    if (!TIFFGetField(input, tag, &value) || !std::isfinite(value) || value <= 0)
        return std::nullopt;
    if (unit == RESUNIT_INCH) return value;
    if (unit == RESUNIT_CENTIMETER) return value * 2.54;
    return std::nullopt;
}
}

prnrip::SourceImage prnrip::readTiff(const std::filesystem::path& path, ImageReadMode mode)
{
    // 1. 安装当前文件专用的错误回调。某些错误标签会被 libtiff 改用默认值，
    // 因此打开成功后仍要检查 errors，避免把损坏的方向信息当作正常输入。
    const bool rgb = mode == ImageReadMode::rgbOnly;
    TiffErrors errors;
    std::unique_ptr<TIFFOpenOptions, decltype(&TIFFOpenOptionsFree)> options(
        TIFFOpenOptionsAlloc(), TIFFOpenOptionsFree);
    if (!options) throw std::bad_alloc();
    TIFFOpenOptionsSetErrorHandlerExtR(options.get(), reportError, &errors);
#ifdef _WIN32
    TIFF* handle = TIFFOpenWExt(path.c_str(), "r", options.get());
#else
    TIFF* handle = TIFFOpenExt(path.c_str(), "r", options.get());
#endif
    std::unique_ptr<TIFF, decltype(&TIFFClose)> input(handle, TIFFClose);
    if (!input || errors.failed)
        throw std::runtime_error("Could not read TIFF: " + std::string(errors.message));
    // 2. 读取第一页的形状与样本定义，确认它能表示为当前灰度输入。
    std::uint32_t width = 0, height = 0;
    std::uint16_t bits = 0, samples = 0, format = 0, photo = 0, orientation = 0, unit = 0;
    TIFFGetField(input.get(), TIFFTAG_IMAGEWIDTH, &width);
    TIFFGetField(input.get(), TIFFTAG_IMAGELENGTH, &height);
    TIFFGetFieldDefaulted(input.get(), TIFFTAG_BITSPERSAMPLE, &bits);
    TIFFGetFieldDefaulted(input.get(), TIFFTAG_SAMPLESPERPIXEL, &samples);
    TIFFGetFieldDefaulted(input.get(), TIFFTAG_SAMPLEFORMAT, &format);
    if (!TIFFGetField(input.get(), TIFFTAG_PHOTOMETRIC, &photo))
        throw std::invalid_argument("TIFF photometric interpretation is required");
    TIFFGetFieldDefaulted(input.get(), TIFFTAG_ORIENTATION, &orientation);
    TIFFGetFieldDefaulted(input.get(), TIFFTAG_RESOLUTIONUNIT, &unit);
    if (!width || !height || width > std::numeric_limits<int>::max()
        || height > std::numeric_limits<int>::max())
        throw std::invalid_argument("Invalid TIFF dimensions");
    std::uint16_t planar=0;
    TIFFGetFieldDefaulted(input.get(),TIFFTAG_PLANARCONFIG,&planar);
    if (bits != 8 || (rgb ? (samples!=3 && samples!=4) : samples!=1) || format != SAMPLEFORMAT_UINT ||
        (rgb ? (photo != PHOTOMETRIC_RGB || planar != PLANARCONFIG_CONTIG)
             : (photo != PHOTOMETRIC_MINISBLACK && photo != PHOTOMETRIC_MINISWHITE)) ||
        TIFFIsTiled(input.get()))
        throw std::invalid_argument("Expected requested strip-based unsigned gray8 or interleaved RGB/RGBA8 TIFF");
    // 多页文件需要调用方明确选页；当前入口要求一张文件对应一幅图。
    if (!TIFFLastDirectory(input.get()))
        throw std::invalid_argument("Multi-page TIFF requires explicit page selection");
    if (orientation < 1 || orientation > 8)
        throw std::invalid_argument("Invalid TIFF orientation");

    std::uint16_t extraCount = 0;
    std::uint16_t* extraTypes = nullptr;
    TIFFGetField(input.get(),TIFFTAG_EXTRASAMPLES,&extraCount,&extraTypes);
    const bool alpha=rgb && samples==4;
    if(alpha ? (extraCount!=1 || (extraTypes[0]!=EXTRASAMPLE_UNASSALPHA && extraTypes[0]!=EXTRASAMPLE_ASSOCALPHA))
             : extraCount!=0)
        throw std::invalid_argument("TIFF requires explicitly tagged RGB alpha, without other extra samples");

    // 3. 保存源元数据。ICC 从 TIFF 管理的内存复制出来，随 SourceImage 返回。
    SourceImage source;
    source.colorModel = rgb ? ColorModel::rgb : ColorModel::gray;
    source.metadata.format = ImageFormat::tiff;
    source.metadata.originalOrientation = static_cast<ImageOrientation>(orientation);
    source.metadata.dpiX = resolution(input.get(), TIFFTAG_XRESOLUTION, unit);
    source.metadata.dpiY = resolution(input.get(), TIFFTAG_YRESOLUTION, unit);
    // 旋转会交换像素的横纵轴，物理采样的横纵轴也须同步交换。
    if (orientation >= 5) std::swap(source.metadata.dpiX, source.metadata.dpiY);
    std::uint32_t profileSize = 0;
    void* profile = nullptr;
    if (TIFFGetField(input.get(), TIFFTAG_ICCPROFILE, &profileSize, &profile)) {
        const auto* bytes = static_cast<const std::uint8_t*>(profile);
        source.metadata.iccProfile.assign(bytes, bytes + profileSize);
    }

    // 4. 顺序解码每行，压缩方式由 libtiff 处理。
    // 按请求模式计算一行的字节容量，读取前核对 scanline，防止写出 Mat 行缓冲。
    cv::Mat pixels(static_cast<int>(height), static_cast<int>(width), CV_MAKETYPE(CV_8U,samples));
    if (TIFFScanlineSize64(input.get()) != std::uint64_t(width)*samples)
        throw std::invalid_argument("Unexpected TIFF scanline size");
    for (std::uint32_t y = 0; y < height; ++y) {
        auto* row = pixels.ptr<std::uint8_t>(y);
        if (TIFFReadScanline(input.get(), row, y) < 0 || errors.failed)
            throw std::runtime_error("Truncated or unsupported TIFF scanline");
        // WhiteIsZero 表示样本 0 为白，统一换成数值越大越亮的灰度。
        if (!rgb && photo == PHOTOMETRIC_MINISWHITE)
            for (std::uint32_t x = 0; x < width; ++x) row[x] = 255 - row[x];
    }
    // 5. 最后依据方向标签扶正图像，后续 RIP 直接使用这块归一化的像素。
    source.pixels = normalize(pixels, orientation);
    if(alpha)compositeWhite(source,extraTypes[0]==EXTRASAMPLE_ASSOCALPHA);
    return source;
}
