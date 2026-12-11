// 从统一入口独立检查方案和输出 ICC，不需要输入图像，也不生成打印文件。
#include "Commands.h"
#include "prnrip/color/CmykPreset.h"
#include "prnrip/mode/CmykMode.h"
#include "prnrip/ColorSeparation.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <string_view>

int runPresetCommand(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--help") {
        std::cout<<"PrnRip preset inspect FILE\n"
                     "Validate schema 1 preset, linked raster mode and CMYK output ICC.\n"
                     "Relative resource paths are based on the preset directory. No output is created.\n";return 0;
    }
    if(argc!=3 || std::string_view(argv[1])!="inspect") {
        std::cerr<<"Expected: PrnRip preset inspect FILE\n";return 2;
    }
    try {
        const auto loaded=prnrip::readCmykPresetFile(argv[2]);
        prnrip::CmykRipJob job;job.rasterMode=loaded.rasterMode;
        const prnrip::PreparedCmykMode prepared(job);
        // 使用标准 sRGB 只检查输出 profile 和默认 RGB→CMYK 变换能否构造。
        // 真正 RIP 仍会按该图像的源 ICC、意图、BPC 构造自己的转换。
        prnrip::ColorSettings settings;settings.printerProfile=loaded.outputProfile;
        settings.missingSource=prnrip::MissingSourceProfile::assumeSrgb;
        const prnrip::ColorSeparator check({},settings);
        std::cout<<"Preset: "<<nlohmann::json(loaded.definition.id).dump()<<"\nRevision: "<<loaded.definition.revision
                 <<"\nRaster mode: "<<nlohmann::json(loaded.rasterMode.id).dump()
                 <<"\nRaster mode path: "<<loaded.rasterModePath.generic_u8string()
                 <<"\nOutput ICC: "<<loaded.outputIccPath.generic_u8string()
                 <<"\nOutput ICC bytes: "<<loaded.outputProfile.bytes.size()<<"\nCMYK output profile: accepted\nOutput order: ";
        for(const auto& id:prepared.outputInkOrder())std::cout<<id;
        std::cout<<"\nSoftware reference; printer compatibility is unverified.\n";return 0;
    } catch(const std::exception& error) {std::cerr<<"PrnRip preset: "<<error.what()<<'\n';return 1;}
}
