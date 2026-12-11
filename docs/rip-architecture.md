# PrnRip 架构与当前进度

截至 2026-12-11，已完成单通道 1/2bpp 和四通道 2bpp 的软件参考 RIP，以及统一 CLI / Qt 演示入口。以下“完成”表示实现与软件验收，不表示驱动、板卡和布面效果已通过实机验证。操作看[README](../README.md)，原理看[数学模型](textile-inkjet-rip-model.md)，教学演示看[学习首页](learning/index.html)。

## 当前流程与完成状态

### 灰度图到 PRN

```mermaid
flowchart TD
    G["完成：灰度8位 PNG/BMP/TIFF/JPEG"] --> D["完成：签名解码、方向归一、元数据"]
    D --> S["完成：毫米 + 输出 DPI 确定网格
未给毫米时保持源像素网格"]
    S --> R["完成：缩小面积平均 / 放大中心线性插值"]
    R --> T{"完成：阶调策略"}
    T --> L["legacy：8位量化
保留原 S01 整数基线"]
    T --> O["连续浮点请求 → 曲线 → ordered8x8"]
    L --> Q["完成：有效档位 → raw 码
单通道1或2bpp"]
    O --> Q
    Q --> W["完成：后段按带生成、位打包
Hoson48 文件关闭后禁止覆盖发布"]
    W --> V["完成：Reader读回与独立黄金字节验收"]
    V -.-> H["待实机：驱动 → 板卡 → 喷头 → 布面测量"]
```

灰度不执行 ICC 色彩变换；ICC 元数据可保留，但不能据此宣称已做颜色管理。极性 direct/reverse 明确请求方向。

### 彩色图到 PRN

```mermaid
flowchart TD
    A["完成：RGB8 PNG/BMP/TIFF/JPEG
PNG/TIFF 部分 RGBA8"] --> B["完成：解码、方向、DPI、嵌入 ICC
支持的 Alpha 在源编码值上合成白底"]
    B --> C["完成：源 ICC
显式覆盖 > 内嵌 > 显式 sRGB 回退"]
    P["完成：CMYK 输出 ICC
手动指定或轻量方案关联"] --> X
    C --> X["完成：LittleCMS
RGB16 → CMYK16 → 四路连续 float32"]
    X --> Y["完成：毫米/DPI → 连续墨路重采样"]
    Y --> F["完成：逐逻辑墨色曲线 → 有效档位 → ordered8x8"]
    F --> M["完成：逻辑 CMYK → 文件槽位置换"]
    M --> W["完成：Hoson48 / 2bpp PRN + ICC/模式/manifest"]
    W --> V["完成：实际 PRN 读回
灰度码图 / 白底墨色示意切换"]
    V -.-> H["待实机：驱动与板卡兼容、喷头动作、布面颜色"]
    X -.-> E["待开发：RGB型输出ICC后的专有分色
多墨、混墨限墨、生产网屏与校准闭环"]
```

Qt/CLI 共用命令和数值库。灰度整链和连续 CMYK 的文件便利入口已有几何之后的同步条带消费；**当前彩色 CLI 为交付 PFM、码图预览，仍可保留整幅中间图**。已有条带加网接口不等于解码、ICC、重采样、输出均已流式化。

| 领域 | 已完成 | 尚未完成 |
|---|---|---|
| 输入 | 灰度/RGB8 四格式；PNG RGBA/tRNS、明确 Alpha 的 TIFF RGBA；ICC/源密度/方向 | CMYK 源图、16位、调色板彩色、更多 TIFF/BMP 子类型 |
| 颜色 | 两份 ICC 实际参与 LittleCMS，意图/BPC；连续 CMYK | RGB 输出 profile 的专有分色、多色目标、显示器色彩管理/软打样 |
| 几何与阶调 | 毫米/DPI、面积/线性采样、曲线、有效档位、有序加网 | 生产校准曲线拟合、总墨量/混墨限墨、生产网屏 |
| 模式 | A 校验 / B 四墨执行 / C 最小 JSON / D1 关联输出 ICC | 完整 CPS 导入、板卡/喷头映射、机型 DPI 能力名单 |
| 编码与性能 | 灰度1/2bpp、彩色2bpp；底层1/2/4/8位打包；CPU SIMD/独立行并行和后段条带 | 公开3/4/8bpp打印模式、3位协议、端到端有界流水线、CUDA |
| 交付 | 新文件保护、GUI与CLI、实际 PRN 预览、软件回归 | 跨平台分发包、BYHX 写出、实机打印验证 |

## 已搭建的工程入口

| 层 | 代码与目标 | 责任及边界 |
|---|---|---|
| 交互 | `app/main.cpp`，产品 `PrnRip` | 唯一 main；英文菜单、直接子命令或显式启动 GUI；无 GUI 操作时不创建 QApplication |
| 命令适配 | `app/*Command.cpp` | 参数检查、组合库、交付 PFM/PNG/ICC/JSON；不把交互放进算法库 |
| Qt 演示 | `app/gui/`，`prnrip_gui_window` | 中文控件、异步 QProcess 调用自身、后台读图/PRN；不重写 RIP 算法 |
| 输入 | `src/input/`，`prnrip_io` | 格式、方向、元数据、白底透明合成；不执行 ICC 变换 |
| 颜色 | `src/color/`，`prnrip_color` | 源 profile 策略、上下文生命周期、数据格式适配 |
| 独立颜色内核 | `libs/colorcontrol/` | 私有 LittleCMS；RGB16→CMYK16；不依赖 Qt/OpenCV/PRN |
| 数值/输出 | `src/{geometry,calibration,halftone,output}/`，`prnrip_core` | 设备网格、曲线、选码、模式、文件发布；不解析 JSON |
| 配置文件 | `src/config/`、`src/mode/RasterModeFile.cpp`、`src/color/CmykPreset.cpp` | `prnrip_mode_io` 与 `prnrip_preset_io`；JSON 私有，不污染数值 API |
| PRN 格式库 | 相邻 `PrnAnalysis` 的 `prn_core` | 实际头部、Reader/Writer、位序和打包；不在 PrnRip 再复制一份实现 |
| 对外契约 | `include/prnrip/` | 三个顶层整链入口 + image/color/geometry/mode/tone/gray；[接口导航](../include/README.md) |
| 兼容/验收 | `compat/include/`、`tests/` | 旧路径仅转发；独立手算/脚本参考；验收工具在 build/tests/bin |

保持 include 与 src 的职责对应，不为减少文件数把独立契约合并成巨型头文件；也不为未来功能创建空 CUDA 实现。新增功能先找所属边界，再加公开契约、独立预期和实现。

## 阶段间传什么

| 数据 | 容器/数值 | 需同时携带的语义 |
|---|---|---|
| 解码图 | SourceImage，gray CV_8UC1 / RGB CV_8UC3 | R/G/B 顺序、源 ICC、方向和 DPI；透明合成标记 |
| 连续墨路 | ContinuousInkImage，每路 CV_32FC1，有限 0..1 | 逻辑通道名、fullSize/origin；是名义请求，不是实际滴量 |
| 设备码 | CmykRaster / gray raw，CV_8UC1 | 编码 bpp、有效码与响应、全局相位；内存每码一字节 |
| 文件槽位 | 按 PreparedCmykMode 返回 Mat 视图 | 逻辑墨色与文件顺序分离，不能再次排列 |
| PRN | 行 → 槽位 → MSB优先打包字节 | Hoson48、每通道行4字节对齐、零填充、输出DPI |

OpenCV 在这里是有行跨度的 CPU 数据容器，不决定像素颜色含义或文件顺序。连续多墨数据是按通道分离的平面，等效 CHW；解码 RGB 是交错 HWC。Packed PRN 则是独立的文件布局，不能直接当作普通 CV_8UC3 图片。

## RGB 到连续 CMYK（已实现）

`ColorSeparator` 准备一次变换，可多次同步 `convertBand`，上下文拥有 profile 字节；同一实例不能被多个线程同时调用。源策略由 `SourceProfile` 决定：显式源 ICC 优先，其次内嵌，缺失时默认拒绝，只有显式同意才使用 sRGB 回退。损坏 ICC 不按缺失静默处理。

`ColorControlAdapter` 精确执行 RGB8×257 → RGB16，LittleCMS 输出 CMYK16，再 /65535 返回 float32。目标必须为 CMYK 的输出设备 profile（prtr）；颜色意图和 BPC 参与计算。RGB 型输出 ICC 即便服务于八墨打印机，也不能直接送入这条四墨链。

### 透明图像的白底边界

PNG RGBA8/RGB+tRNS 与单页条带、交错、明确标记 Alpha 的 TIFF RGBA8 在解码层合成白底。非预乘：`round((c·a+255·(255−a))/255)`；预乘：`c_p+255−a`，拒绝非法 `c_p>a`。这是源编码数值上的合成，暂无线性光合成或背景色选项。ICC 保留，Alpha 不成为墨路。SourceImage 内存入口仍要求 RGB 三通道。

白底不等于强制清零喷墨；纯白仍经过 ICC，在不同 profile/意图下未必绝对零墨。manifest 的 alpha_processing 记录合成策略。

## 四通道 CMYK 2bpp 参考输出（已实现）

`rasterizeCmykWithMode` 按逻辑 C/M/Y/K 应用曲线与档位，四路采用相同 Bayer 相位。`cmykOutputPlanes` 只在输出边界置换为文件槽位，不改变 ICC、曲线或墨色含义。`writeCmykPrn` 的 raw 重载要求整图原点为0；连续请求便利重载在几何之后按带生成 raw。CLI 同时保存连续 PFM、请求预览、raw PNG 和 manifest，以便定位差异。

颜色的当前顺序明确为 **ICC → 连续 CMYK 重采样 → 逐路曲线 → 加网**；更换滤波空间或顺序会改变结果，不能作为无行为变化的重构。

### 彩色物理尺寸与连续墨路重采样（已实现）

`resolveDeviceSize` 在灰度与彩色共用。`N=round(mm·DPI/25.4)`，正数半格向上取整；毫米必须同时给宽高。未给毫米时只修改 DPI 不改变格数，源 DPI 仅作信息。缩小面积平均、放大中心线性插值，x后y；连续路径保留 float32，不在加网前丢失小数。重采样当前要求整图，不能独立缩放各条带再拼接。

## 打印模式配置与墨路映射

A/B/C/D1 是交付阶段名称，不是四种打印模式。

| 阶段 | 实际职责 | 公开入口 |
|---|---|---|
| A 已完成 | 校验 id/revision/encoding/inks/outputChannels；分开墨色、槽位和 raw 码 | RasterMode、ChannelMap |
| B 已完成 | 准备独立不可变快照；四墨排列、曲线与有效码跟随逻辑墨色 | PreparedCmykMode |
| C 已完成 | 严格 schema 1 JSON，读写与禁止覆盖保存 | RasterModeFile；mode inspect/save |
| D1 已完成 | 上层轻量方案引用模式与输出 ICC，加载时拥有字节快照 | CmykPreset；preset inspect |

<a id="打印模式-b-阶段四墨执行与交付"></a>
### 打印模式 B 阶段：四墨执行与交付

`RasterEncoding` 表示文件容量；`DeviceLevels` 将有效 raw 码与归一响应分开，允许稀疏、逆序和非等距。不能由码值大小直接推断实际滴量。`PreparedCmykMode` 当前仅执行四墨2bpp，泛型类型支持更多编码不表示产品已开放更多模式。逻辑墨色 → 文件槽位 → 板卡/喷头编号是三个不同边界，最后一个尚未验证。

## 打印模式 C 阶段：最小 JSON 与统一入口

栅格 JSON 只有 schema、id、revision、bits_per_sample、inks、output_channels 六个必需字段。严格拒绝未知/重复字段、非法类型/范围/UTF-8，最大1MiB；不存 ICC、DPI、曲线。例子见 [resource/modes](../resource/modes/)。文件资源独立于数值核心，可无 LittleCMS 校验与保存。

## 打印模式 D1：关联输出 ICC

上层方案只有 schema、id、revision、raster_mode、output_icc 五项。相对路径相对于方案目录，不取决于运行目录，不展开环境变量。`--preset` 与 --printer-icc/--mode-file/--output-order 互斥；--mode-file 与 --output-order 互斥。源 ICC、意图/BPC、DPI/尺寸、曲线继续属于作业。

结果目录保存 preset.json/raster-mode.json/printer.icc，便于搬移；完整复现仍需源图和作业参数。例子见 [resource/presets](../resource/presets/)。这不是 NeoStampa CPS 解析器。

## Qt 演示窗口

`RipWindow` 组织中文参数、状态、结果；`PictureView` 管缩放/拖动；`IccDescription` 通过独立 LittleCMS 上下文读取嵌入 ICC 描述。描述不是 profile 真伪认证，也不代替实际转换能力校验。

执行时 QProcess 调用当前产品自己的 cmyk-prn 子命令（独立 argv），不拼 shell。QtConcurrent 加载原图与 PRN；工作线程不访问控件。任务中阻止关闭，完成后才启用另存和结果目录按钮；新任务清掉旧缓存，失败不导出旧结果。暂无线程取消、精确进度百分比和可安装发布包。

原图直接显示解码 RGB，不进行显示器 ICC 变换或软打样。通道图必须读取实际 PRN，再按 manifest 归回逻辑 CMYK。默认 raw×85；勾选白底墨色后 `RGB=(1−t)·白+t·对应墨色`，`t=raw/3`，保留缩放/平移。两种都是码图示意，不是实际布面颜色；也不能给逆序码赋予实际滴量含义。原图最长边1600，PRN预览上限1600万设备位置，超限仍可导出完成的PRN。

## Raw 打包与条带输出优化（2026-12-11）

CPU 已有 ordered8x8 的等距档位 SIMD 路径与独立行并行；Writer 复用 prn_core 的1/2/4bpp SIMD打包和有界批量写入。`publishRasterBands` 按行序同步拉取 raw，最多256行，目标约8MiB（单行超预算时至少一行）。生产与消费没有异步队列；ICC/几何仍可整图驻留，不能称为端到端恒定内存。

调用者的 `cv::getNumThreads()` 决定是否并行，小区域串行；结果按全局网屏原点生成。性能探针单独构建，不把机器计时作为 CTest 门槛。基准命令与边界见[验收](validation.md#raw-打包与条带输出优化2026-12-11)。

## GPU 后端与模块化流水线（规划）

2026-12-09 确认的开发约束：后续实现功能时，同时考虑批量并行、条带边界和 GPU 数据驻留，为可替换的计算后端保留接口。当前继续完善 CPU 路径，暂不实现 CUDA，不增加 CUDA 必需依赖。当前灰度与连续 CMYK 文件便利入口在几何之后已采用 CPU 同步条带消费，raw 码按带生成并经 SIMD/并行打包顺序写出；输入解码、ICC 整链和几何仍可整图驻留。颜色转换 API 支持同步条带，下面的可替换后端、执行上下文、异步调度和 GPU 输出抽象仍是设计目标，尚未接入公共 API 或 CLI。

### 算法语义与执行设备分开

图像/墨路含义、DPI、曲线、网屏、码范围与文件格式由作业和模式定义，CPU/CUDA 后端执行同一份语义。用矩阵、张量描述图像，并不意味着必须构造巨型矩阵或调用矩阵乘法；逐像素映射、查表和邻域采样才是当前主要计算。

| 阶段 | GPU 可行性与设计要点 |
|---|---|
| 归一化、极性、曲线 | 各位置独立，适合并行；可以融合执行，减少整幅浮点中间图的读写 |
| ordered8x8 | 每点仅依赖自己的请求和全局坐标，很适合并行；保持相同 Bayer 表、严格大于比较和端点规则 |
| 重采样 | 输出点可并行，但要明确全图变换、采样范围、边界与输入邻域，不能各带独立缩放后拼接 |
| ICC 与分色、限墨 | 批量像素处理有潜力；先在 CPU 解析/校验 profile 并构建变换，再为受支持的矩阵、曲线和 CLUT 提供设备实现。LittleCMS 调用不会自动成为 CUDA；不支持的变换要有明确处理策略 |
| 位打包 | 可以按输出字节或字节组分工，避免线程争写；必须保持位序、尾位和行填充。GPU 打包属后续优化，先保留现有 Writer 作为格式基准 |
| 误差扩散 | 存在邻点与扫描顺序依赖，需要单独设计并行算法、边界残差和一致性契约 |
| 文件解析、模式配置、队列与文件 I/O | 通常由 CPU 管理，和计算后端分离 |

### 需要预留的接口边界

以下是职责约定，具体类型名和源码文件在实现对应能力时确定。避免为了占位增加不可用的 CUDA 函数或空模块；先让 CPU 实现经过相同边界并有独立验收。

| 边界 | 应表达的信息与职责 |
|---|---|
| 计算后端与执行上下文 | 后端能力查询、设备选择、可复用缓冲、异步执行与完成状态。未来可有 CPU/CUDA/自动选择；强制指定不可用后端时应报错，自动选择或降级应可观测。上述选项目前不存在 |
| 条带/图像视图 | 全图与当前区域尺寸、全局原点、通道标识与顺序、数据类型/值域、行跨度、源/目标网格关系。重采样额外取得所需输入邻域；误差扩散额外传递状态 |
| 内存与生命周期 | 明确 host/device 位置、所属设备、所有权及可复用时机。异步操作完成前不能释放或覆盖输入/输出；队列、事件和同步由上下文管理 |
| 准备与批量执行 | 将曲线/网屏/ICC 变换的准备与逐带执行分开，在作业内复用只读参数；一次处理像素或条带批次，避免逐点虚调用、逐点上传 |
| 输出消费接口 | 按顺序消费完成的 raw 条带，当前先复用 PRN Writer。以后若增加 packed 条带或持续供数接口，显式区分格式/布局契约并验收；文件发布继续保证完整性和禁止覆盖 |

`SourceImage` 与现有 `writePrn()` 保持调用入口，对外仍可接受 CPU `cv::Mat`。设备内存留在后端内部或通过明确的视图描述，不能把显存伪装成普通 CPU Mat。公共头应尽量不暴露 CUDA 头文件和队列类型。CPU 实现独立构建；未来 CUDA 作为可选目标或模块接入，具体 CMake 选项在实现时加入。

### 目标流水线与数据驻留

下面是后续执行调度的目标，不表示当前已有异步或流式 RIP。逻辑阶段保持可单独验收，物理执行允许融合多个阶段；彩色当前明确采用 ICC 输出连续请求域的重采样，再执行曲线与加网。未来若替换采样空间或执行顺序，须作为显式策略重新验收，不能因融合计算而悄悄改变数学语义。

```mermaid
flowchart LR
    A["CPU 准备\n解码、元数据、模式与变换构建"] --> B["上传条带\n复用缓冲与只读参数"]
    B --> C["GPU 连续处理（规划）\n几何/颜色变换 → 曲线/限墨 → 加网"]
    C --> D["raw 码或后续可选打包\n完成后下载结果"]
    D --> E["有界输出队列\n按全局顺序消费"]
    E --> F["PRN 文件\n或未来持续供数接口"]
```

优先让一带在同一设备上完成连续计算，避免每个模块都下载回 CPU。曲线、网屏和已准备的颜色变换在作业内驻留，缓冲区重复利用。允许 CPU 准备下一带、GPU 计算当前带、输出线程消费上一带；按能力使用双/多缓冲与异步传输。队列必须有容量上限、顺序约束和反压，不能以无限缓存掩盖处理速度不足。

图像持续变化时，先明确更新范围与生效的条带/作业边界，避免同一输出带混入不同版本的图像或参数。不变内容可以缓存，全部变化则按完整负载核算。未来持续供数要单独定义缓冲不足与设备暂停策略；当前 CLI 仍是完整文件生成后发布。

### 性能目标与一致性验收

高速目标按打印机消费速度反推。若宽度为 w 米、走布速度为 v 米/秒，忽略行对齐与头部时：

```text
R_pixel = (w × dpiX / 0.0254) × (v × dpiY / 0.0254)
R_payload = R_pixel × channels × bpp / 8   [bytes/s]
```

例如假设 1.8 m、60 m/min、600×600 DPI、8 通道、2bpp，约需处理 10 亿设备位置/秒，打包载荷约 2 GB/s。这是负载算例，不是本项目或任何 GPU 的已测性能。还应计入解码、浮点中间图、CPU/GPU 传输与输出链路。

先建立 CPU 分阶段基线，记录每秒设备位置数/通道样本数、端到端条带延迟及尾延迟、I/O 吞吐、传输时间、峰值内存/显存和队列余量。长时间持续吞吐与波动必须满足消费端要求；只测 kernel 耗时或单张图平均耗时不足以证明实时性。多阶段重叠后，最慢阶段决定持续供数上限。

CPU 保持正确性参考。未来固定连续输入的加网与打包争取逐码/逐字节一致；重采样、曲线融合和 ICC 需明确精度、插值、舍入及优化策略。浮点很小的差异也可能跨过阈值，不能仅凭连续值近似相等就宣称最终 PRN 一致。跨设备与不同带高测试应覆盖阈值附近、ROI、非对齐宽度、端点、网屏相位、padding、异步缓冲复用和输出顺序。

后续每个功能设计/评审至少回答五个问题：是否可批量并行；是否依赖邻域或前序状态；是否携带全局坐标与数据语义；是否引入可避免的拷贝/同步；怎样用 CPU 参考和端到端测量验收。当前不要求为每个 CPU 函数立即定义 GPU 版本。

### 外部依据与实施时机

公开商业实践包括 Caldera 的 OpenCL 加速，以及 SmartDFE/Harlequin Direct 的 GPU 原生渲染。厂商的阶段提速或特定文件测试不能直接作为本项目端到端提速承诺。数据交换也可能限制收益。[Caldera 加速说明](https://helpdesk.caldera.com/hc/en-us/articles/4405373224721-Hardware-Acceleration-Overview) · [Caldera 性能边界](https://helpdesk.caldera.com/hc/en-us/articles/4411292205969-Hardware-Acceleration-Tips-and-tricks) · [Hybrid 官方说明](https://hybridsoftware.com/hybrid-software-helix-introduces-smartdfe-version-6-bringing-gpu-native-technology-to-the-digital-front-end/)

数据驻留、批量传输和传输/计算重叠参考 [CUDA 最佳实践](https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/index.html)。未来 CUDA 验证使用受支持 NVIDIA GPU 的 Windows/Linux 环境；现代 CUDA 不支持在 macOS 本地执行，当前 Mac 可继续验证 CPU 路径。后端边界可容纳以后按需求评估的其他设备实现，但不预先承诺移植。[NVIDIA macOS 说明](https://developer.nvidia.com/nvidia-cuda-toolkit-12_5_0-developer-tools-mac-hosts)

实施次序是：CPU 功能开发遵守上述边界 → 建立性能基线和条带接口 → 确定真实吞吐目标与瓶颈 → 再评估 CUDA 原型。首个候选可选完整的“重采样 → 曲线 → ordered8x8”灰度路径，同时测正确性、数据搬运与输出成本；启动时间待以后决定。

## 相邻项目与复用边界

PrnAnalysis 暂不迁入本仓库，使用 CMake PRN_ANALYSIS_DIR 指定源码；所需接口包含 BYHX 读取与批量 Writer。当前依赖目录存在未提交改动，已记录在 [prn-core-reference.json](../libs/prn-core-reference.json)。记录的 HEAD 不是完整依赖版本，单独检出该提交不足以保证构建。ColorControl 所需小内核已合入 libs，来源见 IMPORT.json。CoreProcessingModule 不属于本项目必需依赖，注释采用其中文接口说明和内部步骤风格。

Reader 支持 Hoson48 和未压缩 BYHX84 v1–4，Writer 仍只输出 Hoson48。已有 PRN 变形和从原图生成 PRN 是两条独立流程，不因复用格式库而合并语义。

## 后续开发顺序

1. 近期保持软件演示稳定：用公开可共享的自制诊断图与可分发 profile 建立协作者素材包；先把外部依赖改动在所属仓库正式交付。
2. 拿到设备后，先确认头部、墨序、raw 码义、物理尺寸与驱动接受度，再做单墨阶调和布面颜色校准。DPI能力名单与独立四墨诊断工具按真实需要补，不抢先扩成机型平台。
3. 商业对照先对齐源/目标 ICC、物理网格、分色通道、曲线和加网；八墨与四墨只做结构/纹理观察，不把差异当成颜色误差。
4. 有吞吐目标后，再测端到端阶段耗时/内存与持续输出；在 CPU 正确性基线上评估 CUDA。多墨、更多bpp、生产网屏各自独立立项。

### 对照测试应该分哪些层

源像素/元数据 → ICC连续值 → 重采样 → 曲线 → raw码 → 打包字节 → 实机布面。前层错误不能通过调后层掩盖。固定输入的加网与打包追求逐码/逐字节一致；不同CMM/商业网屏先定义数值容差和比较目的。
