#pragma once
#include "prnrip/color/ColorSettings.h"
#include "prnrip/mode/RasterMode.h"
#include <filesystem>
#include <string>
#include <string_view>
namespace prnrip {
/** @brief 最小四墨方案，只关联已有栅格模式与输出 ICC，不改变栅格 JSON schema。
 *  @note 引用为 UTF-8 路径，相对路径以方案文件所在目录为基准。不展开 ~ 或环境变量。
 *        源 ICC、意图、BPC、DPI、毫米尺寸与曲线继续由作业指定。
 */
struct CmykPresetDefinition {
    std::string id;
    std::uint32_t revision=0;
    std::string rasterMode; ///< JSON 字段 raster_mode，非空且不得含 NUL
    std::string outputIcc; ///< JSON 字段 output_icc，非空且不得含 NUL
};
/** @brief 独立拥有的加载快照，不借用文件或 CMM/GPU 资源。
 *  @note 转换应使用 outputProfile 字节，不再按路径重读。加载只校验文件与模式结构；
 *        四墨执行能力、ICC CMYK 输出类型与转换可用性由 PreparedCmykMode/ColorSeparator 检查。
 */
struct LoadedCmykPreset {
    CmykPresetDefinition definition;
    std::filesystem::path sourcePath; ///< 传入方案文件的绝对路径，供诊断/追溯
    std::filesystem::path rasterModePath; ///< 相对引用解析后的实际模式路径
    std::filesystem::path outputIccPath; ///< 相对引用解析后的实际输出 ICC 路径
    RasterModeDefinition rasterMode; ///< 已读取并校验结构的模式值
    IccProfileData outputProfile; ///< 真正交给 CMM 的独立字节快照
};
/// 严格 schema 1：五个字段必填，未知/重复字段、错误类型/版本/路径拒绝。
/// 最多 1 MiB、32 层；此函数只解析定义，不读关联资源。
CmykPresetDefinition parseCmykPresetJson(std::string_view text);
/// 校验并稳定序列化，引用路径原样保留，不转成机器绝对路径。
std::string serializeCmykPresetJson(const CmykPresetDefinition& preset);
/** @brief 读取方案及关联模式/ICC；资源相对路径以传入的方案路径所在目录为基准。
 *  @throws std::exception JSON/模式不合法、文件缺失/非普通文件、ICC 非 128 字节..64 MiB。
 *  @note 返回词法归一的绝对路径，不沿方案符号链接改换资源基准，不回退默认 ICC。
 *        失败不产生任何输出文件；返回字符串、模式、ICC 字节均独立拥有。
 */
LoadedCmykPreset readCmykPresetFile(const std::filesystem::path& path);
}
