#pragma once
#include <opencv2/core/mat.hpp>
#include <cstdint>
#include <optional>
#include <vector>

namespace prnrip {

//============================================================
// 解码后的图像与源文件信息
// 读图入口见 ImageReader.h；如何把它生成 PRN 见 Rip.h。
//============================================================

/// 像素的颜色含义。解码器可显式读取 gray 或 rgb；灰度 writePrn 入口仍只接受 gray。
enum class ColorModel { gray, rgb };

/// 数据来源。直接传入 cv::Mat 时保留默认的 memory 即可。
enum class ImageFormat { memory, png, bmp, tiff, jpeg };

/**
 * @brief 源文件记载的存放方向，数值沿用 TIFF 的 1～8
 *
 * 前四种的宽高轴相同，后四种需要交换宽高。
 * 解码器已将 pixels 转成左上原点、x 向右、y 向下的图像；
 * originalOrientation 用于追溯源文件，调用方读图后直接使用 pixels。
 */
enum class ImageOrientation {
    topLeft = 1, ///< 标准方向，像素直接使用
    topRight,    ///< 左右翻转后扶正
    bottomRight, ///< 旋转 180 度后扶正
    bottomLeft,  ///< 上下翻转后扶正，BMP 底向上存行也归为此值
    leftTop,     ///< 交换行列后扶正
    rightTop,    ///< 顺时针旋转 90 度后扶正
    rightBottom, ///< 交换行列再旋转 180 度后扶正
    leftBottom   ///< 逆时针旋转 90 度后扶正
};

/**
 * @brief 随像素一起传递的源文件信息
 *
 * 源 DPI 描述原图的物理采样，RipJob 中的 DPI 描述本次输出的物理采样。
 * 灰度模式直接使用原始灰度值；独立 RGB 分色接口用 ICC 字节解释源颜色。
 */
struct SourceMetadata {
    ImageFormat format = ImageFormat::memory; ///< 输入文件类型，或调用方直接提供的内存图像
    ImageOrientation originalOrientation = ImageOrientation::topLeft; ///< 归一化前的源方向
    // 单位为每英寸像素数，轴方向与归一化后的 pixels 一致。
    // TIFF 旋转使宽高交换时，这两个值也一起交换；未知值用 std::nullopt。
    std::optional<double> dpiX;
    std::optional<double> dpiY;
    std::vector<std::uint8_t> iccProfile; ///< 嵌入 ICC 的原始字节，空 vector 表示未提供
    bool alphaCompositedOnWhite = false; ///< 输入含 Alpha／透明色，已在源编码数值上合成白底
};

/**
 * @brief RIP 的图像输入，可来自文件解码，也可由调用方直接构造
 *
 * @note pixels 为非空二维矩阵：gray 用 CV_8UC1；rgb 用 CV_8UC3，按 R/G/B 排列，均为 0～255。
 *       每行可以有额外跨度，例如 OpenCV 的 ROI；处理时逐行取指针。
 *       cv::Mat 按 OpenCV 规则共享像素内存，复制 SourceImage 会共享同一份像素。
 *       若 Mat 引用调用方自己的数组，数组须存活到 writePrn 返回。
 *       调用 writePrn 期间，调用方应保证像素内容稳定。
 */
struct SourceImage {
    cv::Mat pixels; ///< 已归一方向的源图，宽高取 cols/rows
    ColorModel colorModel = ColorModel::gray; ///< pixels 中各通道代表什么
    SourceMetadata metadata{}; ///< 源 DPI、原始方向及 ICC 等随图信息
};

} // namespace prnrip
