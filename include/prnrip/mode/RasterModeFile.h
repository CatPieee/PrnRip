#pragma once
#include "prnrip/mode/RasterMode.h"
#include <filesystem>
#include <string>
#include <string_view>

namespace prnrip {
/**
 * @brief 将 schema 1 JSON 解析为独立拥有的栅格模式，并执行模式结构校验
 * @param text UTF-8 JSON，最多 1 MiB、嵌套最多 32 层；所有规定字段必填。
 * @return 拥有全部名称和档位的模式，不借用 text 的内存。
 * @throws std::invalid_argument 语法、类型、范围、版本、重复/未知/缺失字段或模式不合法。
 * @note schema 与模式 revision 分开。整数不接受浮点数或 bool；response 转为既有 float32
 *       后仍须满足档位契约。仅校验元数据，不代表四墨执行或实际设备支持该模式。
 */
RasterModeDefinition parseRasterModeJson(std::string_view text);

/** @brief 输出稳定的 schema 1 JSON；复用模式校验，保留集合顺序及 float32 数值。
 *  @note 不保存图片、ICC、DPI、曲线、文件路径或计算资源。JSON 类型不暴露到公共接口。
 */
std::string serializeRasterModeJson(const RasterModeDefinition& mode);

/** @brief 从普通文件读取 UTF-8 模式；路径按调用方当前工作目录解析。
 *  @throws std::exception 文件读取失败或 JSON/模式无效。文件内容最多 1 MiB。
 *  @note 当前 schema 不包含外部资源引用，因而没有“相对于 JSON 的资源路径”。
 */
RasterModeDefinition readRasterModeFile(const std::filesystem::path& path);

/**
 * @brief 校验并保存模式到一个新文件；父目录须存在，禁止覆盖，包括输入文件自身
 * @note 先在同一父目录的独占临时目录内写完关闭，再用硬链接独占发布；文件系统须支持
 *       普通文件硬链接。失败不会覆盖目标，正常异常退出会清理临时文件。相对文件名可用。
 *       并发写同一目标只允许一份成功；不自动创建父目录或修改原始模式。
 */
void writeRasterModeFile(const RasterModeDefinition& mode, const std::filesystem::path& output);
}
