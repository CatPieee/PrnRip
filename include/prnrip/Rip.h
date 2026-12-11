#pragma once
#include "prnrip/gray/RipJob.h"
#include "prnrip/image/SourceImage.h"
#include <filesystem>

namespace prnrip {

/**
 * @brief writePrn 把已经解码的源图按作业设置生成一个新的 PRN
 *
 * 当前处理顺序为校验输入、设备网格与重采样、所选阶调处理，再打包并写出。
 * 未指定物理尺寸时，PRN 宽高取 source.pixels 的 cols/rows；指定后按毫米与 DPI 换算。
 *
 * @param source 输入图像。当前要求 gray、非空二维 CV_8UC1、灰度 0～255，
 *               坐标为左上原点。支持行跨度大于宽度的图像，像素在调用期间须保持稳定。
 * @param job 输出模式、正数横纵 DPI、极性、可选毫米宽高、tone 和可选有效档位表。源图元数据随 source 传入，
 *            本模式的输出 DPI 使用 job.dpiX/job.dpiY。
 * @param output 新 PRN 的路径。父目录须已存在，目标文件须为空闲路径。
 * @throws std::exception 输入不合法、分配失败、写出失败或目标已存在时抛出。
 * @note 成功返回时，Writer 已写满全部行并关闭文件，随后才发布到 output。
 *       legacy 在回到 8 位后量化，默认 S01 保留原四级整数公式；ordered8x8 使用连续请求和曲线。
 *       gray1 是单通道 1bpp 软件参考输出，设备识别与档位物理含义仍待实机验证。
 *       灰度入口保留 source.metadata.iccProfile；RGB 使用独立 ColorSeparation 接口。
 *
 * @code
 * #include "prnrip/image/ImageReader.h"
 * #include "prnrip/Rip.h"
 *
 * void printGrayFile()
 * {
 *     const auto source = prnrip::readImage("gray.bmp");
 *     const prnrip::RipJob job{
 *         prnrip::PrintMode::s01Gray2, 600, 600, prnrip::Polarity::direct};
 *     prnrip::writePrn(source, job, "new-output.prn");
 * }
 * @endcode
 * @see readImage, resolveDeviceSize
 */
void writePrn(const SourceImage& source, const RipJob& job,
              const std::filesystem::path& output);

} // namespace prnrip
