// 模式调试入口不读图、不加载 ICC；关闭颜色模块时也可独立检查/保存配置。
#include "Commands.h"
#include "ModeOptions.h"
#include "prnrip/mode/RasterModeFile.h"
#include "prnrip/mode/CmykMode.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <string_view>

namespace {
const char* usage=
 "PrnRip mode inspect FILE\n"
 "PrnRip mode save NEW_JSON [--output-order CMYK | --input FILE]\n"
 "Schema 1: ID/revision, bits_per_sample, logical ink levels, output slots.\n"
 "Save without options exports the built-in CMYK reference; --input validates and copies a mode.\n"
 "New file only; parent directory must exist. No ICC, DPI, curves or external resources in JSON.\n";
}
int runModeCommand(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--help"){std::cout<<usage;return 0;}
    if(argc<3){std::cerr<<usage;return 2;}
    try {
        const std::string_view action=argv[1];
        if(action=="save") {
            auto mode=prnrip::cmyk2ReferenceMode();
            if(argc==5 && std::string_view(argv[3])=="--output-order")mode=referenceModeForOrder(argv[4]);
            else if(argc==5 && std::string_view(argv[3])=="--input")mode=prnrip::readRasterModeFile(argv[4]);
            else if(argc!=3)throw std::invalid_argument("Use either --input or --output-order once");
            prnrip::writeRasterModeFile(mode,argv[2]);
            std::cout<<"Saved mode "<<nlohmann::json(mode.id).dump()<<" -> "<<argv[2]<<'\n';return 0;
        }
        if(action!="inspect" || argc!=3)throw std::invalid_argument("Expected mode inspect FILE or mode save NEW_JSON");
        const auto mode=prnrip::readRasterModeFile(argv[2]);
        std::cout<<"Schema: 1\nMode: "<<nlohmann::json(mode.id).dump()<<"\nRevision: "<<mode.revision
                 <<"\nBits per sample: "<<mode.encoding.bitsPerSample<<"\nLogical inks and effective levels:\n";
        for(const auto& ink:mode.inks) {
            std::cout<<"  "<<nlohmann::json(ink.id).dump()<<":";
            for(const auto& level:ink.levels)std::cout<<" raw="<<level.code<<" response="<<level.response;
            std::cout<<'\n';
        }
        std::cout<<"Output slots:\n";
        for(const auto& binding:mode.outputChannels)std::cout<<"  "<<binding.slot<<" -> "<<nlohmann::json(binding.inkId).dump()<<'\n';
        try {
            prnrip::CmykRipJob job;job.rasterMode=mode;const prnrip::PreparedCmykMode prepared(job);
            std::cout<<"CMYK reference execution: supported (2bpp / ordered8x8 / Hoson48); order=";
            for(const auto& id:prepared.outputInkOrder())std::cout<<id;
            std::cout<<"\nPrinter compatibility: unverified.\n";
        } catch(const std::invalid_argument& error) {
            std::cout<<"CMYK reference execution: unsupported ("<<error.what()<<")\n";
        }
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<"PrnRip mode: "<<error.what()<<'\n';return 1;
    }
}
