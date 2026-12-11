#pragma once
// 私有配置工具：第三方 JSON 类型不进入 include/prnrip。
#include <nlohmann/json.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
namespace prnrip::detail {
using ConfigJson=nlohmann::ordered_json;
ConfigJson parseConfigJson(std::string_view text);
std::string dumpConfigJson(const ConfigJson& json);
void jsonFields(const ConfigJson& object,std::initializer_list<const char*> names,const std::string& where);
std::uint32_t jsonUint32(const ConfigJson& value,const std::string& where);
std::string jsonString(const ConfigJson& value,const std::string& where);
void jsonArray(const ConfigJson& value,const std::string& where);
[[noreturn]] void jsonError(const std::string& where,const std::string& reason);
std::string readConfigText(const std::filesystem::path& path);
void writeNewConfigText(std::string_view text,const std::filesystem::path& output);
}
