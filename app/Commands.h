#pragma once

/**
 * @brief 执行灰度作业，或打印灰度命令帮助
 * @param argc 参数数量；包含程序名。
 * @param argv argv[1] 为 gray1 或 s01-gray2，之后是输入、输出路径与选项。
 * @return 0 成功，1 作业失败，2 命令格式错误；异常在命令边界内转成诊断。
 * @note 菜单和脚本共用，直接调用，不启动子进程。argv 仅在调用期间借用。
 */
int runGrayCommand(int argc, char** argv);

/**
 * @brief 执行 RGB → 连续 CMYK，或打印颜色命令帮助
 * @param argc 参数数量；包含程序名。
 * @param argv argv[1]/[2] 为输入文件/输出目录，之后为 ICC 等选项。
 * @return 0 成功，1 作业失败，2 命令格式错误。
 * @note 仅启用颜色模块时链接。统一入口以 cmyk 作为 argv[0] 再调用。
 *       输出不是彩色 PRN；格式及 ICC 策略见 CmykCommand.cpp 中的帮助。
 */
int runCmykCommand(int argc, char** argv);

/// RGB → 连续 CMYK → 曲线/ordered8x8 → 四通道 2bpp 软件参考 PRN，交付到新目录。
/// argv 形式与连续颜色命令相同，另须 --dpi-x/--dpi-y，可配 --curve-c/m/y/k。
int runCmykPrnCommand(int argc, char** argv);

/// 查看已有 PRN 的格式、几何、BYHX 元数据和 raw 频数；不改写输入，不推断墨色。
/// argv[1] 为路径，可选 argv[2]/[3] 为 --bpp 和位深，返回 0/1/2 的惯例同上述入口。
int runInspectCommand(int argc, char** argv);

/// 独立查看/保存栅格模式 JSON。argv[1] 为 inspect/save，argv[2] 为文件路径。
/// 无 ICC 或图像依赖，关闭颜色模块仍可调用；返回 0 成功、1 失败、2 用法错误。
int runModeCommand(int argc, char** argv);

/// 仅启用颜色时提供 preset inspect FILE，检查方案资源、四墨能力及 CMYK 输出 ICC。
int runPresetCommand(int argc, char** argv);
