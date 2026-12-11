// BMP 解码。主要工作是展开灰度调色板、处理底向上存行，以及核对字节偏移。
#include "ImageDecoders.h"
#include <array>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace {
/**
 * @brief BMP 的文件读取器，统一做范围检查和小端整数读取
 *
 * 文件里的 offset 以整个文件开头为 0。先用 uint64_t 检查范围再 seek，
 * 可在分配大图之前发现截断的文件，头字段也逐项按固定偏移解析。
 */
class BmpInput {
public:
    /**
     * @brief 打开 BMP 并记录实际文件字节数
     * @param path 输入文件路径，打开或获取文件长度失败时抛出异常。
     */
    explicit BmpInput(const std::filesystem::path& path)
        : stream(path, std::ios::binary), length(std::filesystem::file_size(path))
    {
        if (!stream) throw std::runtime_error("Could not open BMP");
    }
    /**
     * @brief 从绝对文件偏移读出指定数量的字节，越界或短读时抛出异常
     * @param offset 相对文件起点的字节偏移。
     * @param data 接收数据的缓冲区，调用方保证至少有 size 字节。
     * @param size 要读取的字节数。
     */
    void read(std::uint64_t offset, void* data, std::size_t size)
    {
        if (offset > length || size > length - offset)
            throw std::runtime_error("Truncated BMP");
        stream.seekg(static_cast<std::streamoff>(offset));
        if (!stream.read(static_cast<char*>(data), static_cast<std::streamsize>(size)))
            throw std::runtime_error("Could not read BMP");
    }
    /// 从 offset 处按小端序读取四字节字段。
    std::uint32_t u32(std::uint64_t offset)
    {
        std::array<unsigned char, 4> bytes{};
        read(offset, bytes.data(), bytes.size());
        return bytes[0] | (std::uint32_t(bytes[1]) << 8)
             | (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
    }
    /// 从 offset 处按小端序读取两字节字段。
    std::uint16_t u16(std::uint64_t offset)
    {
        std::array<unsigned char, 2> bytes{};
        read(offset, bytes.data(), bytes.size());
        return bytes[0] | (std::uint16_t(bytes[1]) << 8);
    }
    std::ifstream stream; ///< 当前输入流，每次 read 都显式定位
    std::uint64_t length; ///< 实际文件长度，单位字节
};
}

prnrip::SourceImage prnrip::readBmp(const std::filesystem::path& path, ImageReadMode mode)
{
    // 1. BMP 文件头占 14 字节，后面是 DIB 图像信息头。
    // 支持的 40/108/124 字节分别对应常见 V3、V4、V5 头。
    const bool rgb = mode == ImageReadMode::rgbOnly;
    BmpInput input(path);
    const auto dibSize = input.u32(14);
    if (dibSize != 40 && dibSize != 108 && dibSize != 124)
        throw std::invalid_argument("BMP requires a Windows V3, V4 or V5 header");
    const auto width = input.u32(18);
    const auto heightBits = input.u32(22);
    // BMP 高度是有符号数，负数表示第一条存储行就是画面顶部。
    // 先按位读取符号，再以无符号方式求绝对值，避免最小负整数取反溢出。
    const bool topDown = (heightBits & 0x80000000u) != 0;
    const std::uint32_t height = topDown ? 0u - heightBits : heightBits;
    if (!width || width > std::numeric_limits<int>::max() ||
        !height || height > std::numeric_limits<int>::max())
        throw std::invalid_argument("Invalid BMP dimensions");
    if (input.u16(26) != 1 || input.u16(28) != (rgb ? 24 : 8) || input.u32(30) != 0)
        throw std::invalid_argument("Expected uncompressed indexed gray8 or RGB24 BMP in requested mode");

    // 2. 8 位 BMP 的像素是调色板索引。先核实调色板、像素偏移与完整行数据。
    // colorsUsed 为零时按完整的 256 项调色板读取。
    const std::uint64_t pixelOffset = input.u32(10);
    const auto usedColors = input.u32(46);
    const std::uint32_t colorCount = rgb ? 0 : (usedColors == 0 ? 256 : usedColors);
    if (colorCount > 256 || pixelOffset < 14u + dibSize + colorCount * 4u)
        throw std::invalid_argument("Invalid BMP palette or pixel offset");
    // BMP 的每条存储行按四字节补齐，宽度之外的 padding 只占文件空间。
    // 先提升到 uint64_t 再乘高度，避免较大图像的长度计算溢出。
    const std::uint64_t stride = ((std::uint64_t(width) * (rgb ? 3u : 1u) + 3) / 4) * 4;
    const std::uint64_t pixelBytes = stride * height;
    if (pixelOffset > input.length || pixelBytes > input.length - pixelOffset)
        throw std::runtime_error("Truncated BMP pixels");
    const auto declaredSize = input.u32(2);
    if (declaredSize && (declaredSize > input.length || declaredSize < pixelOffset + pixelBytes))
        throw std::invalid_argument("Invalid BMP file size");

    // 3. 调色板四字节依次是 B、G、R、保留值。灰度要求 B=G=R。
    // 例如反序调色板中的索引 0 可能代表灰度 255，需按表转换。
    std::array<std::uint8_t, 256> palette{};
    for (std::uint32_t i = 0; i < colorCount; ++i) {
        std::array<std::uint8_t, 4> entry{};
        input.read(14u + dibSize + i * 4u, entry.data(), entry.size());
        if (entry[0] != entry[1] || entry[1] != entry[2])
            throw std::invalid_argument("BMP palette must contain only gray colors");
        palette[i] = entry[0];
    }

    // 4. 记录源方向和源 DPI；BMP 的分辨率字段单位为每米像素数。
    SourceImage source;
    source.colorModel = rgb ? ColorModel::rgb : ColorModel::gray;
    source.metadata.format = ImageFormat::bmp;
    source.metadata.originalOrientation = topDown ? ImageOrientation::topLeft : ImageOrientation::bottomLeft;
    const auto ppmX = input.u32(38), ppmY = input.u32(42);
    if (ppmX && ppmX <= std::numeric_limits<int>::max()) source.metadata.dpiX = ppmX * 0.0254;
    if (ppmY && ppmY <= std::numeric_limits<int>::max()) source.metadata.dpiY = ppmY * 0.0254;
    // V4/V5 颜色类型的两个常量分别为 PROFILE_LINKED 和 PROFILE_EMBEDDED。
    // V5 的 ICC 偏移以 DIB 起点为基准，换成绝对偏移需加文件头的 14 字节。
    if (dibSize >= 108 && input.u32(14 + 56) == 0x4C494E4Bu)
        throw std::invalid_argument("Linked BMP color profiles require an embedded profile");
    if (dibSize == 124 && input.u32(14 + 56) == 0x4D424544u) {
        const std::uint64_t profileOffset = 14u + std::uint64_t(input.u32(14 + 112));
        const auto profileSize = input.u32(14 + 116);
        // ICC 必须落在文件内，并与头部、调色板和像素区避开。
        if (profileOffset < 14u + dibSize + colorCount * 4u ||
            (profileOffset < pixelOffset + pixelBytes && profileOffset + profileSize > pixelOffset) ||
            profileOffset > input.length || profileSize > input.length - profileOffset)
            throw std::invalid_argument("Invalid embedded BMP ICC range");
        source.metadata.iccProfile.resize(profileSize);
        input.read(profileOffset, source.metadata.iccProfile.data(), profileSize);
    }
    // 5. 按文件的存行顺序读取，把行放到左上原点矩阵的正确位置。
    // 每行只读取 width 个索引，跳过文件 padding，再就地展开灰度调色板。
    source.pixels.create(static_cast<int>(height), static_cast<int>(width), rgb ? CV_8UC3 : CV_8UC1);
    for (std::uint32_t row = 0; row < height; ++row) {
        const auto y = topDown ? row : height - 1 - row;
        auto* pixels = source.pixels.ptr<std::uint8_t>(y);
        input.read(pixelOffset + row * stride, pixels, std::size_t(width) * (rgb ? 3u : 1u));
        if (rgb) {
            // BMP 是 B/G/R，输入层统一为 R/G/B，不能留给 ICC 猜顺序。
            for (std::size_t x=0; x<width; ++x) std::swap(pixels[3*x],pixels[3*x+2]);
            continue;
        }
        for (std::uint32_t x = 0; x < width; ++x) {
            if (pixels[x] >= colorCount) throw std::invalid_argument("BMP palette index out of range");
            pixels[x] = palette[pixels[x]];
        }
    }
    return source;
}
