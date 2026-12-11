#pragma once

#include <string>

#include <memory>
#include "colorcontrol/IccTransform.h"

#include "ColorTypes.h"

struct SimulatedRipConfig {
    std::string sourceIccPath;
    std::string printerIccPath;
    RenderingIntent intent = RenderingIntent::RelativeColorimetric;
};

class SimulatedRip {
public:
    /*
     * @brief 构造最小 SimulatedRip，并在构造阶段完成 profile 与 transform 初始化
     * @param config[in] RIP 的基础配置，包括 source ICC、printer ICC 和渲染意图
     * @throw std::runtime_error 当 profile 打开失败或 transform 创建失败时抛出异常
     */
    explicit SimulatedRip(const SimulatedRipConfig& config);

    /*
     * @brief 释放 lcms2 相关资源。
     */
    ~SimulatedRip();

    SimulatedRip(const SimulatedRip&) = delete;
    SimulatedRip& operator=(const SimulatedRip&) = delete;

    /*
     * @brief 将一个 RGB16 颜色点转换为基线 CMYK16 设备值
     * @param rgb[in] 输入颜色点，颜色语义由 source ICC 定义
     * @return 基线 printer ICC 语义下的连续 CMYK16 设备值
     */
    DeviceCmyk16 transformPoint(const Rgb16& rgb) const;

private:
    std::unique_ptr<colorcontrol::IccTransform> m_transform;
};
