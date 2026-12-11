#include "VirtualPrinter.h"

#include <array>
#include <stdexcept>

namespace {

std::runtime_error makeOpenProfileError(const std::string& path) {
    return std::runtime_error("无法打开 printer profile: " + path);
}

}  // namespace

VirtualPrinter::VirtualPrinter(const VirtualPrinterConfig& config) : m_config(config) {
    m_printerProfile = cmsOpenProfileFromFile(m_config.printerIccPath.c_str(), "r");
    if (m_printerProfile == nullptr) {
        throw makeOpenProfileError(m_config.printerIccPath);
    }

    m_labProfile = cmsCreateLab4Profile(nullptr);
    if (m_labProfile == nullptr) {
        closeProfilesAndTransform();
        throw std::runtime_error("创建 VirtualPrinter 的 Lab profile 失败");
    }

    m_transform = cmsCreateTransform(
        m_printerProfile,
        TYPE_CMYK_16,
        m_labProfile,
        TYPE_Lab_16,
        toLcmsIntent(m_config.intent),
        0);

    if (m_transform == nullptr) {
        closeProfilesAndTransform();
        throw std::runtime_error("创建 VirtualPrinter 的 CMYK16 -> Lab16 transform 失败");
    }
}

VirtualPrinter::~VirtualPrinter() {
    closeProfilesAndTransform();
}

LabColor VirtualPrinter::transformPoint(const DeviceCmyk16& device) const {
    if (m_transform == nullptr) {
        throw std::runtime_error("VirtualPrinter 尚未准备好 transform");
    }

    const std::array<cmsUInt16Number, 4> input = {device.c, device.m, device.y, device.k};
    std::array<cmsUInt16Number, 3> output = {0, 0, 0};
    cmsCIELab decoded{};

    cmsDoTransform(m_transform, input.data(), output.data(), 1);
    cmsLabEncoded2Float(&decoded, output.data());

    LabColor lab{};
    lab.L = decoded.L;
    lab.a = decoded.a;
    lab.b = decoded.b;
    return lab;
}

void VirtualPrinter::closeProfilesAndTransform() noexcept {
    if (m_transform != nullptr) {
        cmsDeleteTransform(m_transform);
        m_transform = nullptr;
    }

    if (m_labProfile != nullptr) {
        cmsCloseProfile(m_labProfile);
        m_labProfile = nullptr;
    }

    if (m_printerProfile != nullptr) {
        cmsCloseProfile(m_printerProfile);
        m_printerProfile = nullptr;
    }
}

int VirtualPrinter::toLcmsIntent(RenderingIntent intent) noexcept {
    switch (intent) {
        case RenderingIntent::Perceptual:
            return INTENT_PERCEPTUAL;
        case RenderingIntent::RelativeColorimetric:
            return INTENT_RELATIVE_COLORIMETRIC;
        case RenderingIntent::Saturation:
            return INTENT_SATURATION;
        case RenderingIntent::AbsoluteColorimetric:
            return INTENT_ABSOLUTE_COLORIMETRIC;
    }

    return INTENT_RELATIVE_COLORIMETRIC;
}
