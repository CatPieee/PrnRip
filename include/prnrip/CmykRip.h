#pragma once
#include "prnrip/image/ContinuousInkImage.h"
#include "prnrip/mode/DeviceLevels.h"
#include "prnrip/tone/ToneCurve.h"
#include "prnrip/geometry/GeometrySettings.h"
#include "prnrip/mode/RasterMode.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace prnrip {

/// 四墨计算的规范逻辑顺序；文件输出槽位由模式定义，不代表板卡/喷头编号。
inline constexpr std::array<const char*,4> cmykChannelIds{"C","M","Y","K"};
class PreparedCmykMode;

struct CmykChannelSettings {
    std::vector<TonePoint> curve{}; ///< 目标连续请求 → 加网请求；空值为恒等曲线
    std::optional<DeviceLevels> levels{}; ///< 空值继承模式档位；默认模式为四档等距，显式模式与覆盖冲突则拒绝
};

/// 固定四通道、2bpp、ordered8x8 软件参考模式，不承诺某一驱动可直接使用。
struct CmykRipJob {
    std::uint32_t dpiX=0, dpiY=0; ///< 必须显式提供正数设备 DPI
    std::array<CmykChannelSettings,4> channels{}; ///< 按 C/M/Y/K 分别配置，各通道独立
    std::optional<PhysicalSize> physicalSize{}; ///< 目标毫米矩形；空值保持输入网格，不从元数据猜尺寸
    std::optional<RasterModeDefinition> rasterMode{}; ///< 空值为 CMYK 参考模式；显式模式可排列四墨输出槽位
};

/// 加网后的区域，planes 固定为 C/M/Y/K，二维 CV_8UC1 存 raw 码 0～3。
struct CmykRaster {
    cv::Size fullSize;
    cv::Point origin;
    std::array<cv::Mat,4> planes;
};

/**
 * @brief 将已完成 ICC 变换的连续 CMYK 区域转成四路 2bpp 设备码
 * @param source 四个唯一 C/M/Y/K 逻辑平面，允许任意存放顺序；矩阵同尺寸、CV_32FC1、有限 0～1。
 *               origin 非负，当前区域必须在正数 fullSize 内，支持有行跨度的 ROI。
 * @param channels 按 C/M/Y/K 的曲线和有效响应表；曲线先于加网执行，不额外反相或回到 8 位。
 * @return 新分配的四路 raw 码图，保留 fullSize/origin，输入像素保持不变。
 * @throws std::invalid_argument 通道、几何、数值、曲线或档位配置非法时抛出。
 * @note 四路使用相同的 Bayer 相位，阈值按全局 origin 计算。这是可复现基准，尚无生产网屏优化。
 *       同步 CPU 计算不持有设备资源；计算边界可供未来分带调度或后端替换使用。
 */
CmykRaster rasterizeCmyk(const ContinuousInkImage& source,
                        const std::array<CmykChannelSettings,4>& channels = {});

/// 使用已准备的有效模式加网，结果仍按逻辑 C/M/Y/K 存放；排列只发生在输出边界。
CmykRaster rasterizeCmykWithMode(const ContinuousInkImage& source, const PreparedCmykMode& mode);

/**
 * @brief 校验实际 raw 码并按 mode 的输出槽位返回平面视图，支持完整图或合法区域
 * @note 每路必须使用该逻辑墨色的有效码；不会把缺失墨路补零。返回的 Mat 共享原像素，
 *       不复制或改写设备码；调用方须保持像素稳定，外部数组的原有生命周期约定仍适用。
 *       返回的是文件顺序，不能再冒充逻辑 CmykRaster 传给带模式的 Writer，避免二次排列。
 */
std::array<cv::Mat,4> cmykOutputPlanes(const CmykRaster& raster, const PreparedCmykMode& mode);

/**
 * @brief 将整幅四路 raw 码图写成 48 字节参考头的 PRN，成功关闭后禁止覆盖发布
 * @param raster origin 必须为零，四路必须覆盖 fullSize；码值为 0～3。
 * @param dpiX 横向正数 DPI。
 * @param dpiY 纵向正数 DPI。
 * @param output 新文件路径，父目录须已存在。
 * @throws std::exception 码图、DPI 非法或文件写入/发布失败时抛出。
 * @note 布局为行 → C/M/Y/K → MSB 位打包字节；每通道行补齐到 4 字节，填充为零。
 *       仅能写整图，不能把任意一个 band 当成完整作业；Writer 内部有界分带打包。
 */
void writeCmykPrn(const CmykRaster& raster, std::uint32_t dpiX, std::uint32_t dpiY,
                  const std::filesystem::path& output);

/// 将逻辑 CMYK raw 图按已准备模式排列后写出；文件仍为 Hoson48/2bpp，必须覆盖整图。
void writeCmykPrn(const CmykRaster& raster, const PreparedCmykMode& mode,
                  std::uint32_t dpiX, std::uint32_t dpiY, const std::filesystem::path& output);

/// 整图便利入口：先按 job 的毫米矩形重采样连续墨路，再按条带执行曲线/加网和 raw 输出。
/// 输入必须覆盖整图；省略尺寸时保留输入网格。低层 raw 输出入口不再进行几何变换。
/// 几何及上游 ICC 仍可整图驻留，raw 中间结果不再整图分配；保持网屏全局相位。
void writeCmykPrn(const ContinuousInkImage& source, const CmykRipJob& job,
                  const std::filesystem::path& output);
} // namespace prnrip
