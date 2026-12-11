# 软件验收与设备对照

本页只保留当前覆盖、可复现命令、关键基线及验证边界；多轮相同结果不再逐次堆叠。先用独立预期，再用实际 Reader 复核，避免只让相互依赖的 Reader/Writer 证明正确。构建/操作见[README](../README.md)，流程见[架构](rip-architecture.md)。

## 自动化覆盖

当前本地测试集含66项（新增 packing.pipeline）。阶段整理后的本轮结果见文末。测试数量随配置不同，以 `ctest -N` 为准；下面按能力分组，历史 ASan/OFF 结果不能视为本轮通过。

| 分组 | 数量 | 覆盖 |
|---|---:|---|
| `preset.memory/paths/reject/execution/menu` | 5 | 定义往返、已加载资源所有权、相对路径跨工作目录和整体搬移、坏 schema/模式/ICC 拒绝、互斥参数、手动/方案计算相同、交付方案脱离原资源复用、菜单 7 检查及菜单 2 加载；memory 在 OFF 下仍运行 |
| `mode.json.memory/roundtrip/reject/publication/menu/execution` | 6 | 公共 API float32/NUL/所有权、Python 独立 JSON 参考、schema/类型/重复键/未知字段/大小/深度/UTF-8 拒绝、独占并发保存、菜单查看/另存/加载、实际 PRN 等价和稀疏档位/曲线/冲突拒绝；execution 仅在颜色 ON 下运行 |
| `headers.compat` | 1 | 作为 CMake 库调用方同时包含所有旧入口与新分组路径，编译、链接并运行 KCMY 映射；关闭颜色模块时仍可使用这些类型 |
| `mode.defaults/mapping/reject/levels` | 4 | 参考模式独立值；24×24 源/目标排列；绑定数组无序；一对一 slot/墨组与源集校验；稀疏/逆序/非等距档位；大 slot/raw 码边界和非法数值；该组只验收元数据 |
| `cli.menu` | 1 | 无参数英文菜单/帮助/诊断；1/2bpp、连续 CMYK 和菜单 2 的四通道 PRN 与直接命令逐文件字节一致；中文/空格/成对引号路径、默认值、毫米尺寸、曲线、ICC 覆盖/内嵌/显式回退、跨工作目录回车选默认打印 ICC、非法显式路径不回退、旧颜色命令兼容、错误后继续、取消/EOF、关闭颜色时的诊断 |
| `prn.inspect` | 1 | 两种头、真实位深与频数，损坏/截断/尾随数据及不支持配置拒绝 |
| `cmyk.memory/golden/curves/reject` | 4 | 手写非对称四色黄金字节、独立加网/打包及 Reader 读回、逻辑名称映射、逐路曲线和有效档位、ROI/分带相位、257 行/奇数宽、重复/并发/禁止覆盖、配置拒绝 |
| `cmyk.mode.golden/calibration/reject` | 3 | KCMY 手写两行载荷、Reader、槽位视图不复制像素、曲线与稀疏/逆序档位跟随墨色、准备快照、条带相位、能力/冲突/无效 raw/几何/DPI 拒绝 |
| `cmyk.order` | 1 | 实际 CLI 输出排列、逐行通道段独立参考、PNG 像素/CRC/滤波独立解码、PFM 不变、manifest 实际墨序/索引/档位/预览、错误排列不发布 |
| `color.memory/formats/policy/reject` | 4 | ColorControl 原单点 4096 格点、ROI/条带/生命周期与旧接口、三格式 RGB 等价、TIFF 八方向/大小端/压缩、ICC 策略、PFM 独立读回与禁止覆盖 |
| `color.geometry.size/resample/reject` | 3 | 毫米与非等轴 DPI、半格取整、原网格字节一致、源密度不隐式缩放、独立 ICC/Fraction 浮点滤波参考、PFM/PRN/填充/网屏相位、参数拒绝 |
| `rip.direct/reverse/ramp/reject/no-overwrite` | 5 | 非对称图、全部量化边界、方向与极性、黄金头/载荷/填充、Reader 逐码读回、非法输入和并发禁止覆盖；新 CLI 与旧内存入口一致 |
| `input.formats/metadata/orientation/reject` | 4 | 三格式同图字节一致、签名识别、BMP 灰度调色板、TIFF 大小端/压缩/八方向、DPI 换轴与 ICC 传递、非法子类型 |
| `geometry.size/identity/resample/reject/audit` | 5 | 毫米换算、非等轴 DPI、原尺寸一致、非整数面积/线性及混合缩放；1/2bpp×legacy/ordered 专项、源密度不隐式缩放、半格/端点/填充与参数校验 |
| `binary.memory/golden/levels/curve-geometry/reject` | 5 | 1bpp 黄金字节/显式 Reader、两种极性的全部 256 灰度、1/7/8/9/31/32/33 宽度及 257 行、曲线和小数缩放、并发发布；编码与稀疏/不等距/逆序 raw 响应、3/4/8 位内存选码、ROI/分带/大原点与配置拒绝 |
| `tone.memory/levels/curve/fractional/reject` | 5 | 归一化、曲线/平台/上限、全部 256 灰度、独立递归 Bayer 与有理数预期、ROI/全局原点/不同带高一致、重复输出、非法曲线 |

| `jpeg.decode/metadata/reject/rip` | 4 | 灰度/RGB/YCbCr、顺序/渐进、EXIF八方向/密度优先级、分段ICC、损坏拒绝；同解码像素PNG对拍 |
| `color.alpha` | 1 | 手算白底RGB、PNG RGBA/tRNS、TIFF预乘/非预乘、大小端八方向、ICC保留、PRN/PFM字节对拍 |
| `gui.acceptance/gui.entry-cycle` | 2 | 真控件与真实CLI、方案/手动ICC、PRN读回与另存、两种预览逐像素/还原/缩放、嵌入ICC描述、RGBA原图、重复GUI生命周期 |
| `entry.unified` | 1 | 唯一产品入口；CLI不初始化图形，菜单GUI与--gui启动/关闭 |
| `packing.pipeline` | 1 | 1/2/4/8位按位独立参考、非对齐宽度/填充、灰度和彩色条带便利入口与整图结果、全局相位与失败发布 |

阶调特例保留 `[0,85]` 缩小得42.5；不能提前舍入。浮点重采样的理论0..255边界需抵御舍入越界；正反极性端点均验收。测试程序是可执行规格，具体分组数量和断言以 tests 为准。

## 如何自己验收

1. 按 [资源说明](../resource/README.md) 准备固定ICC/Lena，确认相邻 prn_core 含所需更新；不要用任意ICC冒充固定基线。
2. 执行 `cmake --build build -j 6` 与 `ctest --test-dir build --output-on-failure`。CLI与GUI均使用实际库和文件，不以mock替代数值链。
3. `build/PrnRip` 菜单1启动GUI；选图并查看源ICC，指定打印机CMYK ICC，明确DPI/可选毫米宽高，运行到新目录。
4. 切 C/M/Y/K，看灰度与白底墨色；缩放、切回不应改变位置/数据。核对 manifest 中宽高、DPI、源ICC来源、墨序和透明处理。
5. 菜单8 / inspect 查看 PRN 头与频数。另存后比较文件哈希；跨墨序仅置换槽位，不应改变逻辑PFM。

预览不是布面色差验收；半透明边缘白底合成属于输入策略，不代表一定零墨。

## 可手算的字节基线

2bpp 5×2 raw 两行为 `[0,1,2,3,1]` 和 `[3,2,1,0,3]`；载荷 `1B 40 00 00 E4 C0 00 00`，含头56字节，SHA-256 `4ad547c1200fab965a35baadb7e5a7ba742c5db003f94d77e7f71092d04454eb`。

1bpp 九位置 `100000011` 打包为 `81 80 00 00`。同时校验MSB位序、末字节低位零填充与四字节行对齐。整图/条带、行跨度、不同带高、非对齐宽度、原点和并发不覆盖均须对拍。

## ICC 与真实图参考

4096个RGB格点的CMYK16参考保存在 tests/data/color/reference.csv；来源与两份固定ICC校验值见 [IMPORT.json](../libs/colorcontrol/IMPORT.json)。二进制ICC不入库。源RGB8×257、目标CMYK16/65535的数据单位不能改成浮点百分数误用。

Lena BMP无嵌入ICC，比较时显式指定sRGB。JPEG比较使用“解码后的同像素PNG”，不要求有损压缩前后的结果相同。PNG/TIFF透明输入以手算合成白底的RGB图作参考，PRN、四路PFM与源ICC字节一致。

## 实机与商业 RIP 对照

当前没有设备验证结论。需要分层确认：驱动接受 → 物理尺寸 → 通道对应 → raw动作/有效滴量 → 单墨阶调 → 混墨与布面颜色。先锁定喷头/板卡协议和模式，不由屏幕预览推断打印质量。

### neoStampa 样本的已知结论

- 本机Job1/2是重复一致的BYHX84 v4、307×256、720×600 DPI、8路KCMYGBRO、2bpp；我们四墨Hoson48结果不能直接逐字节比较。
- 商业方案包含ICC之外的Hueman、曲线/LUT、加网与模式配置。部分主输出ICC是RGB空间，不能直接用于我们的CMYK目标接口，也不能从ICC通道数推断物理墨路。
- 唯一已确认的CMYK主输出profile可在软件上转换，但其四路结果不等于完整八墨方案。软件CMM一致也不保证整个RIP一致。
- 公平对照需明确源/输出ICC、意图/BPC、物理网格、有效码、通道、曲线、限墨、网屏和输出格式；未对齐时先比较尺寸/方向/码分布，不宣称布面色差或商业质量排名。

商业图片、PRN、日志、CPS、带内嵌样本图的HTML报告均留本机，不进源码仓库。原始调查可在本机 resource 与 out/neoStampa 查阅；仓库教学页仅使用不依赖商业素材的说明。

## 打印模式与 JSON 验收

A：命名、映射、24×24排列、非法槽位/有效码和非等距响应。B：模式快照独立、曲线/档位跟墨色、KCMY黄金载荷、ROI/全局相位。C：字段/重复键/UTF-8/类型/容量、往返、独占保存及CLI等价。D1：相对路径、加载快照、ICC类型、参数冲突与交付目录整体搬移。

<a id="打印模式-b-阶段四墨输出接入验收"></a>
A/B/C/D1已完成软件验收；逻辑墨色/文件槽位的正确性不代替板卡/喷头映射。对已有文件禁止覆盖，失败不能发布伪完整结果；JSON误选ICC和空文档要在字段/实际路径上说明原因。

## Raw 打包与条带输出优化（2026-12-11）

当前有CPU SIMD、独立行并行、有界Writer批量缓冲，以及灰度/连续CMYK文件入口的后段条带消费；并不表示完整RIP已恒定内存或异步供数。packing.pipeline检查结果一致性，不把计时作为通过条件。

```sh
cmake --build build --target prnrip_packing_benchmark -j 6
python3 tests/run_packing_benchmark.py   build/tests/bin/prnrip_packing_benchmark out/packing-benchmark
```

性能探针应在Release、空闲机器顺序执行；记录线程数、场景、尺寸、bpp、通道、median/min/max、输出字节及哈希。若有基线可执行文件，将它作为脚本第三参数，核对输出一致再比较耗时。仓库不携带基线二进制，本轮整理没有重新跑长时间性能基准，不能据此给端到端加速倍数。

## 当前环境与限制

本机macOS ARM64，Qt6.9，颜色依赖LittleCMS。早期ASan遇到Homebrew TBB退出析构问题，1×1 Mat独立程序亦复现，因此未宣称全套ASan通过。历史JPEG专项UBSan3/3、历史OFF Release45/45是此前记录，不替代当前配置的验证。Windows/Linux GUI、CUDA、实机喷墨均待相应环境。

源仓库之外的依赖和素材要分别交付；当前PrnAnalysis工作树未提交更新的指纹见 [依赖记录](../libs/prn-core-reference.json)。这里的测试结论适用于本机现有工作树与资源，不能外推为纯克隆环境已通过。

## 本轮阶段整理验收

本轮统一架构/进度、文档导航与教学说明，补充源ICC选择、GUI异步状态和条带发布的注释；没有计划改变RIP数值语义。旧长文已在本机 out/review-before-cleanup 保留，源码仓库不上传历史生成目录。本轮重新构建成功，Debug颜色/GUI开启全套 **66/66** 通过（含packing.pipeline）；日志保存在本机 out/validation/review-build.log 与 review-tests.log。Markdown本地文件与锚点检查通过，新教学页JavaScript通过node语法检查；未把浏览器交互验收、OFF构建、sanitizer或性能计时列为本轮结果。Git暂存前另检查忽略规则、文件类型与体积。
