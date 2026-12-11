// PNG 解码。用 libpng 按显式模式保留灰度或 RGB8 样本，并提取源 DPI 与嵌入 ICC。
#include "ImageDecoders.h"
#include "AlphaComposite.h"
#include <png.h>

#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {

// 将文件和 libpng 句柄放在同一个对象中，异常退出时也会按顺序关闭资源。
struct PngInput {
    std::FILE* file = nullptr;
    png_structp png = nullptr;
    png_infop info = nullptr;
    ~PngInput()
    {
        if (png) png_destroy_read_struct(&png, &info, nullptr);
        if (file) std::fclose(file);
    }
};

/**
 * @brief 将 libpng 警告提升为读取错误，防止损坏的 ICC 等元数据被悄悄略过
 * @param png 当前解码句柄。
 * @param message libpng 给出的错误原因，会随 png_error 输出到诊断信息。
 * @note png_error 会跳回 decode 中的 setjmp，再转换为 C++ 异常。
 */
void strictWarning(png_structp png, png_const_charp message)
{
    png_error(png, message);
}

/**
 * @brief 解码 PNG 的像素与元数据，结果写入调用方持有的 source
 * @param input 已打开的文件及 libpng 句柄，所有权在调用方的 PngInput 中。
 * @param source 输出图像，pixels 在这里分配，metadata 在读完后填入。
 * @note libpng 用 longjmp 报错。需要析构的资源均放在调用方栈帧中，
 *       此函数的 setjmp 之后只使用普通局部变量，确保异常时资源能被释放。
 */
void decode(PngInput& input, prnrip::SourceImage& source, prnrip::ImageReadMode mode)
{
    // 1. 设置 C 库的错误返回位置，再检查输入的通道、位深和透明度。
    if (setjmp(png_jmpbuf(input.png)))
        throw std::runtime_error("Invalid or incomplete PNG");
    png_init_io(input.png, input.file);
    png_read_info(input.png, input.info);
    const bool rgb=mode==prnrip::ImageReadMode::rgbOnly;
    const auto type=png_get_color_type(input.png,input.info);
    const bool transparent=png_get_valid(input.png,input.info,PNG_INFO_tRNS)!=0;
    if (png_get_bit_depth(input.png,input.info)!=8 ||
        (rgb ? (type!=PNG_COLOR_TYPE_RGB && type!=PNG_COLOR_TYPE_RGB_ALPHA)
             : (type!=PNG_COLOR_TYPE_GRAY || transparent)))
        throw std::runtime_error("Expected gray8 without transparency or RGB/RGBA8 PNG");
    // tRNS 的透明色先展开为 Alpha；统一在解码完成后执行白底合成。
    if(rgb && transparent)png_set_tRNS_to_alpha(input.png);

    // 2. OpenCV 的行列尺寸使用 int，分配矩阵前检查 libpng 给出的无符号尺寸。
    const auto w = png_get_image_width(input.png, input.info);
    const auto h = png_get_image_height(input.png, input.info);
    if (w > std::numeric_limits<int>::max() || h > std::numeric_limits<int>::max())
        throw std::runtime_error("Image dimensions exceed cv::Mat limits");
    // 3. 普通 PNG 读一遍；交错 PNG 按多个 pass 逐步补齐同一块像素内存。
    const int passes = png_set_interlace_handling(input.png);
    png_read_update_info(input.png, input.info);
    source.pixels.create(static_cast<int>(h), static_cast<int>(w), CV_MAKETYPE(CV_8U,png_get_channels(input.png,input.info)));
    for (int pass = 0; pass < passes; ++pass) {
        for (int y = 0; y < source.pixels.rows; ++y)
            png_read_row(input.png, source.pixels.ptr(y), nullptr);
    }
    // 4. 完整读取尾部，再提取元数据，使读取中发现的文件错误也能反馈给调用方。
    png_read_end(input.png, input.info);
    png_uint_32 resX = 0, resY = 0;
    int unit = 0;
    // pHYs 在单位为米时表示每米像素数，乘 0.0254 得到每英寸像素数。
    if (png_get_pHYs(input.png, input.info, &resX, &resY, &unit) && unit == PNG_RESOLUTION_METER) {
        if (resX) source.metadata.dpiX = resX * 0.0254;
        if (resY) source.metadata.dpiY = resY * 0.0254;
    }
    png_charp name = nullptr;
    int compression = 0;
    png_bytep profile = nullptr;
    png_uint_32 length = 0;
    // libpng 返回已解压的 ICC，复制到 source 后即可独立于解码句柄保存。
    if (png_get_iCCP(input.png, input.info, &name, &compression, &profile, &length))
        source.metadata.iccProfile.assign(profile, profile + length);
    // eXIf 可能携带另一种方向定义，当前返回明确错误，要求调用方先处理方向。
#ifdef PNG_eXIf_SUPPORTED
    png_bytep exif = nullptr;
    png_uint_32 exifLength = 0;
    if (png_get_eXIf_1(input.png, input.info, &exifLength, &exif))
        throw std::invalid_argument("PNG eXIf metadata requires an orientation-aware decoder");
#endif

}

} // namespace

prnrip::SourceImage prnrip::readPng(const std::filesystem::path& path, ImageReadMode mode)
{
    // 打开资源的栈帧位于 decode 外，longjmp 返回后抛异常时仍能正常析构。
    PngInput input;
#ifdef _WIN32
    input.file = _wfopen(path.c_str(), L"rb");
#else
    input.file = std::fopen(path.c_str(), "rb");
#endif
    if (!input.file) throw std::runtime_error("Could not open input: " + path.string());
    input.png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, strictWarning);
    if (!input.png) throw std::bad_alloc();
    input.info = png_create_info_struct(input.png);
    if (!input.info) throw std::bad_alloc();
    SourceImage source;
    source.metadata.format = ImageFormat::png;
    source.colorModel = mode == ImageReadMode::rgbOnly ? ColorModel::rgb : ColorModel::gray;
    decode(input, source, mode);
    if(source.pixels.channels()==4)compositeWhite(source);
    return source;
}
