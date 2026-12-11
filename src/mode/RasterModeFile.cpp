// JSON 只负责把持久化格式变成已有模式对象；不在这里引入 ICC、像素或设备执行策略。
#include "prnrip/mode/RasterModeFile.h"
#include "../config/JsonConfig.h"
#include <cmath>

namespace fs=std::filesystem;
namespace { using namespace prnrip::detail; using Json=ConfigJson; }

prnrip::RasterModeDefinition prnrip::parseRasterModeJson(std::string_view text) {
    const auto doc=parseConfigJson(text);
    jsonFields(doc,{"schema","id","revision","bits_per_sample","inks","output_channels"},"root");
    if(jsonUint32(doc.at("schema"),"schema")!=1)jsonError("schema","only version 1 is supported");
    RasterModeDefinition mode;
    mode.id=jsonString(doc.at("id"),"id");
    mode.revision=jsonUint32(doc.at("revision"),"revision");
    mode.encoding.bitsPerSample=jsonUint32(doc.at("bits_per_sample"),"bits_per_sample");

    // 2. 数值先在宽类型检查再转到工程类型，不把大整数截断成一个看起来合法的码。
    jsonArray(doc.at("inks"),"inks");
    for(std::size_t i=0;i<doc.at("inks").size();++i) {
        const auto where="inks["+std::to_string(i)+"]";const auto& ink=doc.at("inks")[i];
        jsonFields(ink,{"id","levels"},where);ModeInk target;
        target.id=jsonString(ink.at("id"),where+".id");jsonArray(ink.at("levels"),where+".levels");
        for(std::size_t j=0;j<ink.at("levels").size();++j) {
            const auto loc=where+".levels["+std::to_string(j)+"]";const auto& level=ink.at("levels")[j];
            jsonFields(level,{"code","response"},loc);
            const auto code=jsonUint32(level.at("code"),loc+".code");
            const auto& value=level.at("response");
            if(!value.is_number())jsonError(loc+".response","expected a number");
            const auto response=value.get<double>();
            if(!std::isfinite(response) || response<0 || response>1)jsonError(loc+".response","expected finite 0..1");
            target.levels.push_back({code,static_cast<float>(response)});
        }
        mode.inks.push_back(std::move(target));
    }
    jsonArray(doc.at("output_channels"),"output_channels");
    for(std::size_t i=0;i<doc.at("output_channels").size();++i) {
        const auto loc="output_channels["+std::to_string(i)+"]";const auto& item=doc.at("output_channels")[i];
        jsonFields(item,{"slot","ink_id"},loc);
        mode.outputChannels.push_back({jsonUint32(item.at("slot"),loc+".slot"),jsonString(item.at("ink_id"),loc+".ink_id")});
    }
    // 3. 复用 A 的唯一语义校验；浮点转换后若两档响应重合，同样在此拒绝。
    validateRasterModeDefinition(mode);return mode;

}

std::string prnrip::serializeRasterModeJson(const RasterModeDefinition& mode) {
    validateRasterModeDefinition(mode);
    Json doc={{"schema",1},{"id",mode.id},{"revision",mode.revision},{"bits_per_sample",mode.encoding.bitsPerSample},
              {"inks",Json::array()},{"output_channels",Json::array()}};
    for(const auto& ink:mode.inks) {
        Json levels=Json::array();
        for(const auto& level:ink.levels)levels.push_back({{"code",level.code},{"response",level.response}});
        doc["inks"].push_back({{"id",ink.id},{"levels",std::move(levels)}});
    }
    for(const auto& item:mode.outputChannels)doc["output_channels"].push_back({{"slot",item.slot},{"ink_id",item.inkId}});
    return dumpConfigJson(doc);
}

prnrip::RasterModeDefinition prnrip::readRasterModeFile(const fs::path& path) {
    try{return parseRasterModeJson(readConfigText(path));}
    catch(const std::exception& error){throw std::invalid_argument("Raster mode file '"+path.generic_u8string()+"': "+error.what());}
}
void prnrip::writeRasterModeFile(const RasterModeDefinition& mode,const fs::path& output) {
    const auto text=serializeRasterModeJson(mode);writeNewConfigText(text,output);
}
