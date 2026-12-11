// 首版内存 API 的适配层。实际计算集中在 Rip.cpp 连接的处理步骤中。
#include "prnrip/gray/GrayRip.h"
#include "prnrip/Rip.h"

namespace prnrip {

void writeS01Gray2(const cv::Mat& gray, const GrayJob& job,
                   const std::filesystem::path& output)
{
    // 把首版参数转换成统一作业；cv::Mat 在这里浅拷贝，共享输入的像素内存。
    writePrn({gray, ColorModel::gray},
             {PrintMode::s01Gray2, job.dpiX, job.dpiY, job.polarity}, output);
}

} // namespace prnrip
