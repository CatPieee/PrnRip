// 原单点接口委托共享批量内核，保留配置与数值约定。
#include "SimulatedRip.h"
#include <array>
#include <fstream>
#include <stdexcept>
namespace {
std::vector<std::uint8_t> readProfile(const std::string& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f)throw std::runtime_error("Cannot open ICC: "+path);
    auto n=f.tellg();if(n<128 || n>64*1024*1024)throw std::invalid_argument("Invalid ICC size");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(n));f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(bytes.data()),n))throw std::runtime_error("Incomplete ICC");
    return bytes;
}
}
SimulatedRip::SimulatedRip(const SimulatedRipConfig& config)
    :m_transform(std::make_unique<colorcontrol::IccTransform>(readProfile(config.sourceIccPath),
       readProfile(config.printerIccPath),config.intent,false)){}
SimulatedRip::~SimulatedRip()=default;
DeviceCmyk16 SimulatedRip::transformPoint(const Rgb16& rgb) const {
    const std::array<std::uint16_t,3> input{rgb.r,rgb.g,rgb.b};
    std::array<std::uint16_t,4> result{};
    m_transform->transformRgb16(input.data(),result.data(),1);
    return {result[0],result[1],result[2],result[3]};
}
