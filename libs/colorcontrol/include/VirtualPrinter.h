#pragma once

#include <string>

#include <lcms2.h>

#include "ColorTypes.h"

struct VirtualPrinterConfig {
    std::string printerIccPath;
    RenderingIntent intent = RenderingIntent::RelativeColorimetric;

    bool enableNoise = false;
    double noiseSigmaLab = 0.0;

    bool enableDrift = false;
    double driftScale = 0.0;

    bool enableQuantization = false;
};

class VirtualPrinter {
public:
    /*
     * @brief 构造最小 VirtualPrinter，并在构造阶段完成 profile 与 transform 初始化
     * @param config[in] VirtualPrinter 的基础配置，包括 printer ICC、渲染意图和扰动参数
     * @throw std::runtime_error 当 profile 打开失败或 transform 创建失败时抛出异常
     */
    explicit VirtualPrinter(const VirtualPrinterConfig& config);

    /*
     * @brief 释放 lcms2 相关资源
     */
    ~VirtualPrinter();

    VirtualPrinter(const VirtualPrinter&) = delete;
    VirtualPrinter& operator=(const VirtualPrinter&) = delete;

    /*
     * @brief 将一个 CMYK16 设备值转换为打印后的 Lab 浮点颜色
     * @param device[in] 输入的连续 CMYK16 设备值
     * @return 对应的 Lab 浮点颜色
     */
    LabColor transformPoint(const DeviceCmyk16& device) const;

private:
    void closeProfilesAndTransform() noexcept;
    static int toLcmsIntent(RenderingIntent intent) noexcept;

private:
    VirtualPrinterConfig m_config;
    cmsHPROFILE m_printerProfile = nullptr;
    cmsHPROFILE m_labProfile = nullptr;
    cmsHTRANSFORM m_transform = nullptr;
};
