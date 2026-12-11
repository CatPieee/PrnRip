// 文件层只读模式与 ICC 字节；颜色解释和执行能力由既有计算层检查。
#include "prnrip/color/CmykPreset.h"
#include "prnrip/color/ProfileReader.h"
#include "prnrip/mode/RasterModeFile.h"
#include "../config/JsonConfig.h"
#include <stdexcept>
namespace fs=std::filesystem;
namespace {
using namespace prnrip::detail;
void validate(const prnrip::CmykPresetDefinition& p) {
    if(p.id.empty() || p.revision==0)jsonError("preset","requires a nonempty ID and positive revision");
    for(const auto* ref:{&p.rasterMode,&p.outputIcc})
        if(ref->empty() || ref->find('\0')!=std::string::npos)jsonError("preset path","must be nonempty without NUL");
}
fs::path resolve(const fs::path& parent,const std::string& ref) {
    const auto p=fs::u8path(ref);return (p.is_absolute()?p:parent/p).lexically_normal();
}
}
prnrip::CmykPresetDefinition prnrip::parseCmykPresetJson(std::string_view text) {
    const auto doc=parseConfigJson(text);
    jsonFields(doc,{"schema","id","revision","raster_mode","output_icc"},"CMYK preset");
    if(jsonUint32(doc.at("schema"),"schema")!=1)jsonError("preset schema","only version 1 is supported");
    CmykPresetDefinition p;
    p.id=jsonString(doc.at("id"),"id");p.revision=jsonUint32(doc.at("revision"),"revision");
    p.rasterMode=jsonString(doc.at("raster_mode"),"raster_mode");p.outputIcc=jsonString(doc.at("output_icc"),"output_icc");
    validate(p);return p;
}
std::string prnrip::serializeCmykPresetJson(const CmykPresetDefinition& p) {
    validate(p);return dumpConfigJson({{"schema",1},{"id",p.id},{"revision",p.revision},
                                      {"raster_mode",p.rasterMode},{"output_icc",p.outputIcc}});
}
prnrip::LoadedCmykPreset prnrip::readCmykPresetFile(const fs::path& path) {
    LoadedCmykPreset loaded;loaded.sourcePath=fs::absolute(path).lexically_normal();
    try{loaded.definition=parseCmykPresetJson(readConfigText(loaded.sourcePath));}
    catch(const std::exception& error){throw std::invalid_argument("CMYK preset file '"+loaded.sourcePath.generic_u8string()+"': "+error.what());}
    // 一次读入快照；执行期间不再访问原资源，也不按启动工作目录查找相对引用。
    loaded.rasterModePath=resolve(loaded.sourcePath.parent_path(),loaded.definition.rasterMode);
    loaded.outputIccPath=resolve(loaded.sourcePath.parent_path(),loaded.definition.outputIcc);
    loaded.rasterMode=readRasterModeFile(loaded.rasterModePath);
    if(!fs::is_regular_file(loaded.outputIccPath))throw std::runtime_error("Output ICC is not a regular file: "+loaded.outputIccPath.string());
    loaded.outputProfile=readIccProfileFile(loaded.outputIccPath);return loaded;
}
