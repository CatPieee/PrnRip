// 公共 API 的数值与所有权验收；不加载图像/ICC，亦可独立编译检查 JSON 文件层。
#include "prnrip/mode/RasterModeFile.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() {
    try {
        auto original=prnrip::cmyk2ReferenceMode();
        original.id=std::string("mode\0tail",9); // 合法 JSON 字符串中的 NUL 也必须完整保存。
        original.inks[0].levels[1].response=std::nextafter(0.25f,1.0f);
        original.inks[0].levels[2].response=std::nextafter(0.75f,0.0f);
        auto text=prnrip::serializeRasterModeJson(original);
        const auto parsed=prnrip::parseRasterModeJson(text);
        text.assign(text.size(),'x'); // 解析结果不借用输入字符串。
        if(parsed.id!=original.id || parsed.inks[0].levels[1].response!=original.inks[0].levels[1].response ||
           parsed.inks[0].levels[2].response!=original.inks[0].levels[2].response)
            throw std::runtime_error("JSON changed float32 responses or string ownership");
        if(prnrip::serializeRasterModeJson(parsed)!=prnrip::serializeRasterModeJson(original))
            throw std::runtime_error("JSON roundtrip changed the mode");
        // 不能先把一个非法内存模式写成文件，再等读取时才发现；序列化本身须校验。
        original.revision=0;
        try {prnrip::serializeRasterModeJson(original);throw std::runtime_error("Invalid mode serialized");}
        catch(const std::invalid_argument&) {}
        for(const auto* invalid:{"{\"schema\":1,\"schema\":1}","[]","{bad","{\"x\":1e999}"}) {
            try {prnrip::parseRasterModeJson(invalid);throw std::runtime_error("Invalid JSON accepted");}
            catch(const std::invalid_argument&) {}
        }
        std::cout<<"Mode JSON public API float32 and ownership verified\n";return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
