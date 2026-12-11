// 不加载 CMM 的文件层验收：schema 往返、资源解析与加载结果的独立所有权。
#include "prnrip/color/CmykPreset.h"
#include "prnrip/mode/RasterModeFile.h"
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
namespace fs=std::filesystem;
namespace {
struct Temporary {
    fs::path path;
    Temporary(){std::random_device random;for(int i=0;i<32;++i){
        auto p=fs::temp_directory_path()/("prnrip-preset-test-"+std::to_string(random()));
        if(fs::create_directory(p)){path=std::move(p);return;}}
        throw std::runtime_error("Cannot create test directory");}
    ~Temporary(){std::error_code ignored;fs::remove_all(path,ignored);}
};
void write(const fs::path& path,const std::string& text){
    std::ofstream f(path,std::ios::binary);f<<text;f.close();if(!f)throw std::runtime_error("Fixture write failed");
}
}
int main(int argc,char** argv){
    try {
        if(argc!=2)throw std::invalid_argument("Expected resource directory");
        Temporary temp;fs::create_directory(temp.path/"files");
        fs::copy_file(fs::path(argv[1])/"icc/cmyk.icc",temp.path/"files/output.icc");
        prnrip::writeRasterModeFile(prnrip::cmyk2ReferenceMode(),temp.path/"files/mode.json");
        prnrip::CmykPresetDefinition p{"test \"preset\"",1,"files/mode.json","files/output.icc"};
        const auto serialized=prnrip::serializeCmykPresetJson(p);
        if(prnrip::serializeCmykPresetJson(prnrip::parseCmykPresetJson(serialized))!=serialized)
            throw std::runtime_error("Preset definition roundtrip changed values");
        write(temp.path/"preset.json",serialized);
        const auto loaded=prnrip::readCmykPresetFile(temp.path/"preset.json");
        const auto bytes=loaded.outputProfile.bytes;
        write(temp.path/"files/output.icc","bad");write(temp.path/"files/mode.json","{}");
        fs::remove(temp.path/"preset.json");
        if(bytes.size()<128 || loaded.outputProfile.bytes!=bytes || loaded.rasterMode.id!="cmyk2-reference" ||
           loaded.definition.rasterMode!=p.rasterMode || !loaded.outputIccPath.is_absolute())
            throw std::runtime_error("Loaded preset does not independently own resolved resources");
        p.outputIcc=std::string("bad\0path",8);
        try {prnrip::serializeCmykPresetJson(p);throw std::runtime_error("NUL path serialized");}
        catch(const std::invalid_argument&) {}
        std::cout<<"Preset schema, relative resources and owned snapshots verified\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
