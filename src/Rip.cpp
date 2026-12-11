// 作业流程入口。阅读顺序为输入校验 → 目标网格与重采样 → 所选阶调处理 → PRN 发布。
#include "prnrip/Rip.h"
#include "prnrip/geometry/DeviceGrid.h"
#include "prnrip/tone/GrayTone.h"
#include "prnrip/tone/Halftone.h"
#include "geometry/Resample.h"
#include "halftone/GrayQuantizer.h"
#include "halftone/ToneOperations.h"
#include "output/PublishPrn.h"
#include <stdexcept>

namespace prnrip {

void writePrn(const SourceImage& source, const RipJob& job,
              const std::filesystem::path& output)
{
    // 1. 确认当前入口支持这项作业，且输出的物理采样已经明确。
    const auto& mode = printModeSpec(job.mode);
    const auto& levels = job.levels ? *job.levels : mode.levels;
    validateDeviceLevels(mode.encoding, levels);
    if (job.dpiX == 0 || job.dpiY == 0)
        throw std::invalid_argument("Both DPI values must be positive");
    if (job.polarity != Polarity::direct && job.polarity != Polarity::reverse)
        throw std::invalid_argument("Unsupported gray polarity");

    if (job.tone.halftone != HalftoneMethod::legacy && job.tone.halftone != HalftoneMethod::ordered8x8)
        throw std::invalid_argument("Unsupported halftone method");
    validateToneCurve(job.tone.curve);
    if (job.tone.halftone == HalftoneMethod::legacy && !job.tone.curve.empty())
        throw std::invalid_argument("Tone curves require ordered8x8 halftoning");

    // 2. 图像方向由解码器统一；这里检查像素的颜色含义、形状和位深。
    const cv::Mat& gray = source.pixels;
    if (source.colorModel != ColorModel::gray || gray.empty() ||
        gray.dims != 2 || gray.type() != CV_8UC1)
        throw std::invalid_argument("Expected a nonempty 8-bit single-channel image");

    // 3. 先按作业确定设备网格，再对源灰度重采样，确保尺寸与边缘覆盖已确定。
    const cv::Size targetSize = resolveDeviceSize(gray.size(), job);
    if (job.tone.halftone == HalftoneMethod::legacy) {
        // legacy 先回到 8 位；默认 S01 保留旧公式，其余配置按有效响应表取最近档。
        const cv::Mat deviceGray = resampleGray8(gray, targetSize);
        publishRasterBands(output,targetSize,1,mode.encoding,job.dpiX,job.dpiY,
            [&](int y,int rows) {
                const auto band=deviceGray.rowRange(y,y+rows);
                cv::Mat codes=job.mode==PrintMode::s01Gray2 && !job.levels
                    ? quantizeGray2(band,job.polarity)
                    : quantizeNearest(grayToTone(band,job.polarity),mode.encoding,levels);
                return std::vector<cv::Mat>{codes};
            });
    } else {
        // 重采样保留全局几何与小数；后续连续请求、曲线及 raw 码只保留一个条带。
        const cv::Mat deviceGray=resampleGray32(gray,targetSize);
        publishRasterBands(output,targetSize,1,mode.encoding,job.dpiX,job.dpiY,
            [&](int y,int rows) {
                const auto requested=grayToTone(deviceGray.rowRange(y,y+rows),job.polarity);
                const auto corrected=detail::applyToneCurveValidated(requested,job.tone.curve);
                return std::vector<cv::Mat>{detail::orderedGrayValidated(corrected,mode.encoding,levels,{0,y})};
            });
    }
}

} // namespace prnrip
