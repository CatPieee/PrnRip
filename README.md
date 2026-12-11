# PrnRip

数码印花软件参考 RIP：灰度图 → 单通道 1/2bpp PRN；RGB/RGBA 图 → ICC → 连续 CMYK → 四通道 2bpp PRN。统一产品为 `PrnRip`，英文交互菜单、中文 Qt 演示窗口。当前输出 Hoson48 参考布局，尚未做实机兼容与布面颜色验证。

先看[当前流程与进度](docs/rip-architecture.md#当前流程与完成状态)，演示学习看[离线学习首页](docs/learning/index.html)。

## 源码仓库与本地依赖

仓库保存 C++/Python 源码、CMake、文档及最小 JSON 示例；不上传 build/out、ICC、图片、PRN、CPS 或商业报告内嵌样本。忽略不代表删除，本机资源继续可用。资源清单与固定测试条件见 [resource/README.md](resource/README.md)。

**本仓库目前不是自包含交付。** PRN 文件层通过 CMake 复用相邻 `../PrnAnalysis` 的 `prn_core`。当前需要该目录尚未提交的 BYHX/Writer 等更新；[依赖状态记录](libs/prn-core-reference.json)保存 HEAD、接口文件指纹及限制。单独检出记录中的 HEAD 不能代替这份工作树；暂不迁入或绑定子模块。ColorControl 所需小内核已合入 [libs/colorcontrol](libs/colorcontrol/README.md)。

## 构建和运行

要求 C++17、CMake≥3.20、OpenCV4（core/imgproc/imgcodecs）、libpng、libtiff≥4.5、libjpeg、nlohmann_json≥3.11；默认颜色 ON，额外需要 pkg-config/lcms2。GUI 可选，需 Qt6 Widgets/Concurrent，验收时另需 Qt6 Test；自动验收需 Python3。Windows/Linux GUI 和安装包尚未验证。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DPRN_ANALYSIS_DIR=../PrnAnalysis -DPRNRIP_BUILD_GUI=ON
cmake --build build -j 6
build/PrnRip
# 或直接进入 GUI
build/PrnRip --gui
```

Qt 不在默认搜索路径时，通过 `-DCMAKE_PREFIX_PATH=/实际/Qt/路径` 指定。当前 Mac 的 Qt6.9 与 SDK26.5 曾有 AGL 路径差异，本机缓存使用旧 SDK 的 AGL Framework；这是本机环境处理，不应复制成所有机器的硬编码。

只编译灰度可用 `-DPRNRIP_ENABLE_COLOR=OFF -DPRNRIP_BUILD_GUI=OFF`；正式构建不含验收工具可设 `-DBUILD_TESTING=OFF`。产品仅一个 `build/PrnRip`，测试辅助程序放 `build/tests/bin/`。GUI 关闭后：菜单启动返回菜单，--gui 启动退出程序。CLI 子命令不初始化图形系统。

| 菜单 | 作用 |
|---|---|
| 1 | GUI |
| 2 | RGB → 四通道 PRN |
| 3 / 4 | 灰度 → 1bpp / 2bpp PRN |
| 5 | RGB → 连续 CMYK |
| 6 | 栅格模式 JSON 查看/保存 |
| 7 | 输出 ICC 方案检查 |
| 8 | PRN 头与 raw 统计 |
| 9 / 0 | 帮助 / 退出 |

### 运行前准备

菜单/GUI 的默认打印机 ICC 指向 `resource/icc/cmyk.icc`，**源码仓库不携带该二进制文件**。单独取得固定资源，或手动选择自己的 CMYK 输出 ICC。完整颜色/GUI回归还需 `resource/icc/srgb.icc` 和 `resource/LenaRGB.bmp`；不同 profile 不能冒充同一数值测试基线。灰度自动测试大多自行生成输入图。

## RGB 到四通道 2bpp PRN

```sh
# out 父目录先存在，具体作业目录必须是新目录。
mkdir -p out
build/PrnRip cmyk-prn my-image.png out/my-job \
  --source-icc /path/to/source.icc --printer-icc /path/to/printer-cmyk.icc \
  --dpi-x 600 --dpi-y 600 --intent relative --bpc no
```

有内嵌源 ICC 时可省略 --source-icc。源策略为显式覆盖 > 内嵌 > 显式同意 sRGB；缺失默认拒绝，无 ICC 且确定按 sRGB 解释时用 `--assume-srgb yes`。profile 非空但损坏不静默回退。源 ICC 和输出 ICC **均实际参与 LittleCMS 计算**；打印机目标必须是 CMYK 输出 profile。

需要指定物理矩形时同时加 `--width-mm 25.4 --height-mm 25.4`。`N=round(mm·DPI/25.4)`；不指定毫米时保留源网格，仅改变 DPI 不 resize；源 DPI 元数据不自动决定尺寸。缩小面积平均、放大中心线性插值，在 ICC 后的连续 CMYK 域完成。随后逐路曲线 → ordered8x8 → 设备码 → 墨序排列 → 打包。

可加 `--curve-c FILE.csv` 等逐路曲线、`--output-order KCMY` 或 `--mode-file resource/modes/cmyk2-reference-KCMY.json`；显式模式与手动墨序互斥。输出新作业目录包含 output.prn、四路 PFM/请求预览/raw预览、实际 ICC、模式和 manifest。`*-codes.png` 固定 raw×85，不模拟布面颜色；manifest 最后写完才表示目录交付完成。

## RGB 到连续 CMYK

```sh
build/PrnRip cmyk my-image.png out/continuous \
  --assume-srgb yes --printer-icc /path/to/printer-cmyk.icc
```

返回四路 CV_32FC1 名义请求 0..1；PFM 保留数值，PNG 仅作强度观察。此命令不输出 PRN，可用于把 ICC/重采样与加网问题分开检查。

## 灰度与加网

```sh
build/PrnRip gray1 gray.png out/gray1.prn --dpi-x 600 --dpi-y 600 --halftone ordered8x8
build/PrnRip s01-gray2 gray.png out/gray2.prn --dpi-x 600 --dpi-y 600 --halftone ordered8x8
```

支持 gray8 PNG/BMP/TIFF/JPEG，不做 ICC 灰度变换。CLI 默认 legacy，菜单默认 ordered8x8；legacy 保留 S01 整数基线，ordered8x8 保留连续小数，可用 --tone-curve 两列 CSV 控制请求。默认 direct，--polarity reverse 反向解释灰度请求。

文件 bpp 与有效档位分开：内存 raw 始终 CV_8UC1，每位置一字节；文件阶段才按1/2bpp打包。底层编码扩展不等于已开放3/4/8bpp生产模式。详细范围与数学见[灰度实现](docs/gray-pipeline.md)。

## JSON 模式与手动验证

```sh
build/PrnRip mode inspect resource/modes/cmyk2-reference.json
build/PrnRip mode save resource/modes/cmyk2-reference.json out/new-mode.json
build/PrnRip preset inspect resource/presets/generic-cmyk2.json
```

栅格 JSON 只持久化编码、有效档位和墨序；上层轻量方案关联模式与输出 ICC。使用 `cmyk-prn ... --preset resource/presets/generic-cmyk2.json` 时，不再同时给 --printer-icc/--mode-file/--output-order。示例引用的 ICC 要另外准备。源 ICC、DPI、意图/BPC、尺寸与曲线仍属于作业参数。

<a id="关联输出-icc-的轻量方案"></a>
完整字段与资源相对路径规则见[架构中的C/D1配置](docs/rip-architecture.md#打印模式-c-阶段最小-json-与统一入口)。这不是 NeoStampa CPS 导入功能。

## 查看已有 PRN（Hoson / BYHX）

```sh
build/PrnRip inspect /path/to/file.prn
```

读取 Hoson48 与未压缩 BYHX84 v1–4，报告头部、位深和 raw 频数，不猜墨色。写出仍是 Hoson48，不支持 BYHX 写出。

## Qt 软件演示窗口

窗口区域为输入图像/源 ICC、RIP/输出 ICC、尺寸/DPI、执行、预览与交付。源 ICC 与打印机 ICC 分开填写；“作业方案 JSON”只接受方案文件，单独用 ICC 时该项留空。内嵌 ICC 显示描述名称与字节数；未嵌入、无描述、损坏会区分提示。

彩色入口支持 RGB8 PNG/BMP/TIFF/JPEG；PNG RGBA/tRNS、明确 Alpha 的 TIFF RGBA（含预乘）先合成白底，界面说明处理。BMP 仍只接 RGB24，灰度 JPEG 用菜单3/4。JPEG 支持8位 RGB/YCbCr、顺序/渐进、EXIF八方向与分段ICC；CMYK/YCCK、损坏ICC和截断文件拒绝。完整输入契约见架构与灰度文档。

原图显示解码 RGB，不作显示器 ICC 转换/软打样。实际 PRN 读回后按 manifest 归回逻辑 C/M/Y/K；默认灰度 0→黑、3→白，勾选“白底墨色预览”后0→白、3→对应墨色，中间码渐变。切换保留缩放/平移、不改 PRN，属于码值示意。PRN预览上限1600万格，超限仍可导出完成作业。任务中阻止关闭，尚无强制取消和精确进度。

“另存 PRN 文件”不覆盖目标。单独 PRN 不包含完整 ICC/墨序解释，协作时宜另行分享整个作业目录。暂未提供免安装 app/Windows 包。

## 阅读代码

建议按 `app/main.cpp → app/*Command.cpp → include/prnrip/ → src/对应模块` 阅读。先看接口的输入/输出、值域、坐标与所有权，再看内部步骤。[接口导航](include/README.md)列出分组；[教学总览](docs/learning/rip-walkthrough.html)将公式、对象和执行步骤连在一起。

| 目录 | 职责 |
|---|---|
| app | 交互、参数和作业文件交付 |
| include/prnrip | 公开数据契约及同步计算接口 |
| src | 解码、ICC适配、几何、曲线、加网、模式、发布 |
| libs/colorcontrol | 已纳入的颜色内核；来源与指纹记录 |
| compat/include | 旧头路径转发，不复制实现 |
| tests | 手工输入与独立数值/字节参考、GUI真实后端验收 |
| resource | 本地素材 + 入库的小型JSON示例 |
| docs | 五份主要Markdown + 离线教学HTML |

## 软件验收

```sh
ctest --test-dir build --output-on-failure
# 分模块例子
ctest --test-dir build -R 'color.alpha|gui.acceptance|packing.pipeline' --output-on-failure
```

最新覆盖、结果与限制见[验收记录](docs/validation.md)。部分测试需本地资源和特定版本的相邻 prn_core；克隆源码不代表这些条件已就绪。CUDA、实机喷墨和布面色差未验收。未来开发保持模块化与可替换后端边界，当前暂不实现 CUDA。
