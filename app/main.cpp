// 统一用户入口：所有菜单和逐项提问集中在这里。
// 命令处理分别在 GrayCommand / CmykCommand，算法仍由各自的库负责。
#include "Commands.h"
#ifdef PRNRIP_HAS_GUI
#include "gui/GuiEntry.h"
#endif

#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using Arguments = std::vector<std::string>;
enum class PromptExit { cancelled, endOfInput };

/**
 * @brief 将菜单收集的字符串直接交给现有命令处理器
 * @param args 含 argv[0] 的完整参数；不拼 shell 命令，空格和中文路径可原样传入。
 * @param command 灰度或颜色命令处理器。
 * @return 命令处理器的退出码。
 * @note 必须在字符串全部组装完成后取 data()，避免 vector 扩容使指针失效。
 */
int invoke(Arguments args, int (*command)(int, char**))
{
    std::vector<char*> argv;
    for (auto& arg : args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    return command(static_cast<int>(args.size()), argv.data());
}

void help()
{
    std::cout<<"PrnRip --gui: open the Qt window (when built with GUI support).\n";
    std::cout << "PrnRip: run without arguments for the interactive menu, or use these commands.\n"
                 "Grayscale image -> single-channel PRN:\n";
    invoke({"PrnRip", "--help"}, runGrayCommand);
#ifdef PRNRIP_HAS_COLOR
    std::cout << "\nRGB -> continuous CMYK:\n";
    invoke({"PrnRip cmyk", "--help"}, runCmykCommand);
    std::cout << "\nRGB -> four-channel reference PRN:\n";
    invoke({"PrnRip cmyk-prn", "--help"}, runCmykPrnCommand);
    std::cout << "\nInspect an output ICC preset:\n";
    invoke({"PrnRip preset", "--help"}, runPresetCommand);
#else
    std::cout << "\nColor support is disabled. Reconfigure with -DPRNRIP_ENABLE_COLOR=ON to enable it.\n";
#endif
    std::cout << "\nInspect an existing PRN:\n";
    invoke({"PrnRip inspect", "--help"}, runInspectCommand);
    std::cout << "\nInspect or save a raster mode JSON:\n";
    invoke({"PrnRip mode", "--help"}, runModeCommand);
}

/**
 * @brief 读取一行，空行选用默认值；路径可粘贴成对的单/双引号
 * @param label 提问文本；fallback 用于空行；path 为 true 时移除路径外层引号。
 * @throws PromptExit :q 取消当前作业，EOF 结束整个菜单，均不当作作业错误。
 * @note 只去除整对外层引号，不解释反斜杠、环境变量或 shell 转义。
 */
std::string prompt(std::string_view label, std::string_view fallback = {}, bool path = false)
{
    std::cout << label;
    if (!fallback.empty()) std::cout << " [" << fallback << ']';
    std::cout << ": " << std::flush;
    std::string value;
    if (!std::getline(std::cin, value)) throw PromptExit::endOfInput;
    if (!value.empty() && value.back() == '\r') value.pop_back();
    if (value == ":q") throw PromptExit::cancelled;
    if (value.empty()) value = fallback;
    if (path && value.size() >= 2 && (value.front() == '"' || value.front() == '\'')
        && value.back() == value.front())
        value = value.substr(1, value.size() - 2);
    return value;
}

std::string requiredPath(std::string_view label)
{
    auto value = prompt(label, {}, true);
    if (value.empty()) throw std::invalid_argument("Path must not be empty");
    return value;
}

void option(Arguments& args, std::string_view key, std::string value)
{
    args.emplace_back(key);
    args.push_back(std::move(value));
}

/** @brief 收集灰度参数，转为与脚本相同的参数列表，交由同一处理器校验执行。 */
int grayMenu(std::string_view mode)
{
    Arguments args{"PrnRip", std::string(mode)};
    args.push_back(requiredPath("Input grayscale PNG/BMP/TIFF/JPEG path"));
    args.push_back(requiredPath("Output PRN path (new file; parent directory must exist)"));
    option(args, "--dpi-x", prompt("Horizontal DPI", "600"));
    option(args, "--dpi-y", prompt("Vertical DPI", "600"));
    option(args, "--polarity", prompt("Polarity direct / reverse (direct maps gray 0 to the lowest response)", "direct"));
    option(args, "--halftone", prompt("Halftone legacy / ordered8x8", "ordered8x8"));
    auto width = prompt("Target width in mm (leave blank to keep the source pixel grid)");
    if (!width.empty()) {
        option(args, "--width-mm", std::move(width));
        option(args, "--height-mm", prompt("Target height in mm (required with width)"));
    }
    auto curve = prompt("Tone curve CSV path (blank = none; ordered8x8 only)", {}, true);
    if (!curve.empty()) option(args, "--tone-curve", std::move(curve));
    return invoke(std::move(args), runGrayCommand);
}

/** @brief 独立的模式调试：先看 JSON 字段/档位/槽位，再决定是否用于真实 RIP。
 *  @note main.cpp 只收集参数；读写和校验与 CLI 共用，不在菜单里再写一套解析器。
 */
int modeMenu()
{
    std::cout<<"1. Inspect and validate a mode JSON (no image or ICC needed)\n"
               "2. Save a built-in reference or validated copy to a new JSON\n";
    const auto action=prompt("Select a mode action");
    if(action=="1")return invoke({"PrnRip mode","inspect",requiredPath("Input mode JSON path")},runModeCommand);
    if(action!="2")throw std::invalid_argument("Please select mode action 1 or 2");
    Arguments args{"PrnRip mode","save",requiredPath("Output mode JSON path (new file)")};
    const auto source=prompt("Input mode JSON to copy (blank = built-in CMYK reference)",{},true);
    if(source.empty())option(args,"--output-order",prompt("Reference output ink order (uppercase permutation of CMYK)","CMYK"));
    else option(args,"--input",source);
    return invoke(std::move(args),runModeCommand);
}

#ifdef PRNRIP_HAS_COLOR
/** @brief 收集 ICC 设置；内嵌源 ICC 与显式 sRGB 回退沿用核心的优先级和拒绝策略。 */
int colorMenu(bool makePrn=false)
{
    Arguments args{makePrn?"PrnRip cmyk-prn":"PrnRip cmyk"};
    args.push_back(requiredPath("Input RGB PNG/BMP/TIFF/JPEG path"));
    args.push_back(requiredPath("Output directory (new directory; parent directory must exist)"));
    bool usePreset=false;
    if(makePrn){
        auto preset=prompt("Output ICC preset JSON path (blank = configure manually)",{},true);
        usePreset=!preset.empty();
        if(usePreset)option(args,"--preset",std::move(preset));
    }
    // 用构建时确定的资源路径定位示例 profile，避免依赖启动程序时的工作目录。
    // 用户仍可输入其他路径；默认值只用于菜单，不改变脚本的必填参数约定。
    if(!usePreset)option(args, "--printer-icc", prompt("Printer CMYK ICC path (Enter = bundled Generic CMYK test profile)",
                                       PRNRIP_DEFAULT_PRINTER_ICC, true));
    auto source = prompt("Source RGB ICC path (blank = use embedded ICC if present)", {}, true);
    if (!source.empty()) option(args, "--source-icc", std::move(source));
    else option(args, "--assume-srgb", prompt("Assume sRGB when embedded ICC is missing? yes / no", "no"));
    option(args, "--intent", prompt("Rendering intent relative / absolute / perceptual / saturation", "relative"));
    option(args, "--bpc", prompt("Black point compensation yes / no", "no"));
    if(makePrn){
        option(args,"--dpi-x",prompt("Horizontal DPI","600"));
        option(args,"--dpi-y",prompt("Vertical DPI","600"));
    }
    auto width=prompt("Target width in mm (blank = keep the source pixel grid)");
    if(!width.empty()){
        option(args,"--width-mm",std::move(width));
        option(args,"--height-mm",prompt("Target height in mm (required with width)"));
        if(!makePrn){
            option(args,"--dpi-x",prompt("Horizontal DPI","600"));
            option(args,"--dpi-y",prompt("Vertical DPI","600"));
        }
    }
    if(makePrn){
        if(!usePreset){
            auto mode=prompt("Raster mode JSON path (blank = built-in reference)",{},true);
            if(!mode.empty())option(args,"--mode-file",std::move(mode));
            else option(args,"--output-order",prompt("PRN output ink order (uppercase permutation of CMYK)","CMYK"));
        }
        for(const auto* channel:{"c","m","y","k"}){
            auto curve=prompt(std::string(channel)+" channel tone curve CSV (blank = identity)",{},true);
            if(!curve.empty())option(args,std::string("--curve-")+channel,std::move(curve));
        }
    }
    return invoke(std::move(args),makePrn?runCmykPrnCommand:runCmykCommand);
}
#endif

/** @brief 菜单循环：单个作业失败后仍可继续操作；取消和输入结束不会创建半份作业。 */
int interactiveMenu(char* executable)
{
    std::cout << "PrnRip: enter :q at any job prompt to return to the menu; press Enter for defaults.\n";
    for (;;) {
#ifdef PRNRIP_HAS_GUI
        std::cout << "\n1. Open GUI\n";
#else
        std::cout << "\n1. Open GUI (disabled in this build)\n";
#endif
#ifdef PRNRIP_HAS_COLOR
        std::cout << "2. RGB -> CMYK 2bpp PRN (software reference; device compatibility unverified)\n";
#else
        std::cout << "2. RGB -> CMYK 2bpp PRN (disabled in this build)\n";
#endif
        std::cout << "3. Grayscale -> 1bpp PRN (software reference; device compatibility unverified)\n"
                     "4. Grayscale -> 2bpp PRN\n";
#ifdef PRNRIP_HAS_COLOR
        std::cout << "5. RGB -> continuous CMYK (four float planes and previews)\n";
#else
        std::cout << "5. RGB -> continuous CMYK (disabled in this build)\n";
#endif
        std::cout << "6. Raster mode JSON: inspect / save (no image or ICC needed)\n";
#ifdef PRNRIP_HAS_COLOR
        std::cout << "7. Inspect output ICC preset (no input image needed)\n";
#else
        std::cout << "7. Inspect output ICC preset (disabled in this build)\n";
#endif
        std::cout << "8. Inspect PRN header and raw-code statistics\n"
                     "9. Command-line help\n";
        std::cout << "0. Exit\n";
        try {
            const auto choice = prompt("Select an option", "0");
            if (choice == "0") return 0;
            if (choice == "9") { help(); continue; }
            if(choice=="1"){
#ifdef PRNRIP_HAS_GUI
                // GUI 事件循环在主线程运行，关闭窗口后恢复同一菜单。
                char* guiArgv[]{executable,nullptr};
                const auto code=runGui(1,guiArgv);
                std::cout<<"GUI closed (code "<<code<<"). Returning to the menu.\n";
#else
                std::cerr<<"GUI support is disabled. Reconfigure with -DPRNRIP_BUILD_GUI=ON.\n";
#endif
                continue;
            }
            int result = 0;
            if (choice == "3" || choice == "4")
                result = grayMenu(choice == "3" ? "gray1" : "s01-gray2");
            else if (choice == "5" || choice == "2") {
#ifdef PRNRIP_HAS_COLOR
                result = colorMenu(choice=="2");
#else
                std::cerr << "Color support is disabled. Reconfigure with -DPRNRIP_ENABLE_COLOR=ON.\n";
                continue;
#endif
            } else if(choice=="8") {
                Arguments args{"PrnRip inspect",requiredPath("Input PRN path")};
                auto bits=prompt("Bpp 1 / 2 / 4 / 8 (blank = use header or unambiguous inference)");
                if(!bits.empty())option(args,"--bpp",std::move(bits));
                result=invoke(std::move(args),runInspectCommand);
            } else if(choice=="6") {
                result=modeMenu();
            } else if(choice=="7") {
#ifdef PRNRIP_HAS_COLOR
                result=invoke({"PrnRip preset","inspect",requiredPath("Input output-ICC preset JSON path")},runPresetCommand);
#else
                std::cerr<<"Color support is disabled. Reconfigure with -DPRNRIP_ENABLE_COLOR=ON.\n";continue;
#endif
            } else {
                std::cerr << "Please select 0-9.\n";
                continue;
            }
            std::cout << (result == 0 ? "Job completed.\n" : "Job failed. Review the diagnostics above and try again.\n");
        } catch (PromptExit reason) {
            if (reason == PromptExit::endOfInput) return 0;
            std::cout << "Current job cancelled.\n";
        } catch (const std::exception& error) {
            std::cerr << "PrnRip: " << error.what() << '\n';
        }
    }
}
} // namespace

/**
 * @brief 唯一交互入口，同时保留可供自动化调用的灰度命令与 cmyk 子命令
 * @return 命令模式返回作业退出码；菜单正常退出/EOF 返回 0。
 */
int main(int argc, char** argv)
{
    if (argc == 1) return interactiveMenu(argv[0]);
    const std::string_view command(argv[1]);
    if(command=="--gui"){
        if(argc!=2){std::cerr<<"Usage: PrnRip --gui\n";return 2;}
#ifdef PRNRIP_HAS_GUI
        return runGui(argc,argv);
#else
        std::cerr<<"GUI support is disabled. Reconfigure with -DPRNRIP_BUILD_GUI=ON.\n";return 2;
#endif
    }
    if (command == "--help" && argc == 2) { help(); return 0; }
    if (command == "inspect") return runInspectCommand(argc-1,argv+1);
    if (command == "mode") return runModeCommand(argc-1,argv+1);
    if (command == "cmyk" || command == "cmyk-prn" || command == "preset") {
#ifdef PRNRIP_HAS_COLOR
        if(command=="preset")return runPresetCommand(argc-1,argv+1);
        // 移去统一入口的程序名，使处理器仍看到 argv[1] 为输入路径。
        return command=="cmyk"?runCmykCommand(argc-1,argv+1):runCmykPrnCommand(argc-1,argv+1);
#else
        std::cerr << "Color support is disabled. Reconfigure with -DPRNRIP_ENABLE_COLOR=ON.\n";
        return 2;
#endif
    }
    if (command == "gray1" || command == "s01-gray2") return runGrayCommand(argc, argv);
    help();
    return 2;
}
