// 文件入口只负责识别格式和分派；每种格式的像素与元数据解析在各自 Reader 中。
#include "prnrip/image/ImageReader.h"
#include "ImageDecoders.h"
#include <array>
#include <fstream>
#include <stdexcept>

prnrip::SourceImage prnrip::readImage(const std::filesystem::path& path)
{ return readImage(path, ImageReadMode::grayOnly); }

prnrip::SourceImage prnrip::readImage(const std::filesystem::path& path, ImageReadMode mode)
{
    if(mode != ImageReadMode::grayOnly && mode != ImageReadMode::rgbOnly)
        throw std::invalid_argument("Unsupported image read mode");
    // 1. 先读文件签名，改扩展名后的同一图像也能进入正确的解码器。
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Could not open input: " + path.string());
    std::array<unsigned char, 8> signature{};
    input.read(reinterpret_cast<char*>(signature.data()), signature.size());
    const std::array<unsigned char, 8> pngSignature{137, 80, 78, 71, 13, 10, 26, 10};
    if (signature == pngSignature) return readPng(path, mode);
    if (signature[0] == 'B' && signature[1] == 'M') return readBmp(path, mode);
    if (signature[0]==0xff && signature[1]==0xd8 && signature[2]==0xff) return readJpeg(path,mode);
    // 2. TIFF 以 II/MM 表示字节序，标识 42 为经典 TIFF，43 为 BigTIFF。
    const bool little = signature[0] == 'I' && signature[1] == 'I'
        && (signature[2] == 42 || signature[2] == 43) && signature[3] == 0;
    const bool big = signature[0] == 'M' && signature[1] == 'M'
        && signature[2] == 0 && (signature[3] == 42 || signature[3] == 43);
    if (little || big) return readTiff(path, mode);
    // 3. 对不认识或截断的签名返回错误，由 CLI 打印原因并结束作业。
    throw std::invalid_argument("Unsupported or truncated image signature (expected PNG, BMP, TIFF or JPEG)");
}
