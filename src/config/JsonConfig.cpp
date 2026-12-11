#include "JsonConfig.h"
#include <fstream>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;
namespace prnrip::detail {
namespace {
constexpr std::size_t maxBytes=1024*1024;
// 每次保存占有独立临时目录；发布成功或正常异常退出后均清理。
struct Staging {
    fs::path path;
    explicit Staging(const fs::path& parent) {
        std::random_device random;
        for(int n=0;n<32;++n) {
            auto candidate=parent/(".prnrip-config-"+std::to_string(random()));
            if(fs::create_directory(candidate)){path=std::move(candidate);return;}
        }
        throw std::runtime_error("Cannot reserve a temporary configuration directory");
    }
    ~Staging(){std::error_code ignored;fs::remove(path/"config.json",ignored);fs::remove(path,ignored);}
};
}
[[noreturn]] void jsonError(const std::string& where,const std::string& reason) {
    throw std::invalid_argument("JSON "+where+": "+reason);
}
ConfigJson parseConfigJson(std::string_view text) {
    // ICC 的头部常以零字节开头，JSON 解析器会将其报告为空输入；先给出真实文件类型。
    if(text.size()>=40 && static_cast<unsigned char>(text.front())<9 && text.substr(36,4)=="acsp")
        jsonError("document","selected file is an ICC profile, not JSON; use the output/printer ICC field");
    if(text.size()>maxBytes)jsonError("document","configuration exceeds 1 MiB");
    auto content=text;
    if(content.substr(0,3)=="\xef\xbb\xbf")content.remove_prefix(3);
    if(content.find_first_not_of(" \t\r\n")==std::string_view::npos)
        jsonError("document","file contains no JSON content");
    try {
        // DOM 通常保留最后一次同名字段，先拒绝重复，避免隐式覆盖。
        std::vector<std::set<std::string>> objects;
        auto callback=[&](int depth,ConfigJson::parse_event_t event,ConfigJson& value) {
            if(depth>32)jsonError("document","nesting exceeds 32 levels");
            if(event==ConfigJson::parse_event_t::object_start)objects.emplace_back();
            if(event==ConfigJson::parse_event_t::key && !objects.back().insert(value.get<std::string>()).second)
                jsonError("document","duplicate key: "+value.get<std::string>());
            if(event==ConfigJson::parse_event_t::object_end)objects.pop_back();
            return true;
        };
        return ConfigJson::parse(text.begin(),text.end(),callback);
    } catch(const ConfigJson::exception& error) {
        // 错误上下文可能带坏字节，转义后显示，确保诊断仍是有效 UTF-8。
        jsonError("document",ConfigJson(error.what()).dump(-1,' ',true,ConfigJson::error_handler_t::replace));
    }
}
std::string dumpConfigJson(const ConfigJson& json) {
    auto text=json.dump(2)+"\n";
    if(text.size()>maxBytes)jsonError("document","serialized configuration exceeds 1 MiB");
    return text;
}
void jsonFields(const ConfigJson& object,std::initializer_list<const char*> names,const std::string& where) {
    if(!object.is_object())jsonError(where,"expected an object");
    for(const auto& item:object.items()) {
        bool known=false;for(const auto* name:names)if(item.key()==name){known=true;break;}
        if(!known)jsonError(where+"."+item.key(),"unknown field");
    }
    for(const auto* name:names)if(!object.contains(name))jsonError(where+"."+name,"missing field");
}
std::uint32_t jsonUint32(const ConfigJson& value,const std::string& where) {
    if(!value.is_number_integer() || (!value.is_number_unsigned() && value.get<std::int64_t>()<0))
        jsonError(where,"expected a uint32 integer (not a float or bool)");
    const auto n=value.get<std::uint64_t>();
    if(n>std::numeric_limits<std::uint32_t>::max())jsonError(where,"integer exceeds uint32");
    return static_cast<std::uint32_t>(n);
}
std::string jsonString(const ConfigJson& value,const std::string& where) {
    if(!value.is_string())jsonError(where,"expected a string");
    return value.get<std::string>();
}
void jsonArray(const ConfigJson& value,const std::string& where) {
    if(!value.is_array())jsonError(where,"expected an array");
}
std::string readConfigText(const fs::path& path) {
    if(!fs::is_regular_file(path))throw std::runtime_error("Configuration path is not a regular file: "+path.string());
    std::ifstream file(path,std::ios::binary);
    if(!file)throw std::runtime_error("Cannot open configuration: "+path.string());
    // 多读一个字节来发现超限，不依赖可在读取期间变化的文件长度。
    std::string text(maxBytes+1,'\0');file.read(text.data(),static_cast<std::streamsize>(text.size()));
    if(file.bad())throw std::runtime_error("Cannot read configuration: "+path.string());
    text.resize(static_cast<std::size_t>(file.gcount()));return text;
}
void writeNewConfigText(std::string_view text,const fs::path& output) {
    const auto parent=output.has_parent_path()?output.parent_path():fs::path(".");Staging staging(parent);
    std::ofstream file(staging.path/"config.json",std::ios::binary);
    file.write(text.data(),static_cast<std::streamsize>(text.size()));file.close();
    if(!file)throw std::runtime_error("Cannot finish configuration JSON");
    // 硬链接独占发布；已有目标和并发抢占都明确失败，不覆盖。
    fs::create_hard_link(staging.path/"config.json",output);
}
}
