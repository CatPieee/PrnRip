#pragma once
#include "ColorTypes.h"
#include <cstddef>
#include <memory>
#include <vector>

namespace colorcontrol {
/// 构造标准 sRGB 的独立 ICC 字节，用于显式允许的未标记 RGB。
std::vector<std::uint8_t> makeSrgbProfile();
/**
 * @brief 独立 CPU ICC 上下文，公共接口只接收原始 profile 和 RGB16/CMYK16
 * @note 每实例拥有独立 lcms2 context。同步、非并发；生命周期不借用外部配置。
 */
class IccTransform {
public:
    IccTransform(const std::vector<std::uint8_t>& source,
                 const std::vector<std::uint8_t>& printer,
                 RenderingIntent intent, bool blackPointCompensation);
    ~IccTransform();
    IccTransform(const IccTransform&)=delete;
    IccTransform& operator=(const IccTransform&)=delete;
    /**
     * @brief 交错 RGB16 三分量数组 → 交错 CMYK16 四分量数组，均为 0～65535
     * @param rgb 输入容量至少 pixelCount*3；非零批次时指针有效。
     * @param cmyk 输出容量至少 pixelCount*4，不能与输入重叠。
     * @param pixelCount 像素数；零为无操作，过大批次在计数或寻址溢出前报错。
     */
    void transformRgb16(const std::uint16_t* rgb,std::uint16_t* cmyk,std::size_t pixelCount);
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
}
