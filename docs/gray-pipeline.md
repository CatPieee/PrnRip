# 灰度流水线实现

当前模式 `s01-gray2` 输出单通道 2bpp，新增 `gray1` 输出单通道 1bpp 软件参考文件。两者复用图像输入、重采样、曲线与发布路径。调用入口是 `readImage(path)` → `writePrn(source, job, output)`；构建与命令示例见[项目 README](../README.md)，完整规划见[架构](rip-architecture.md)。

## 输入与元数据契约

入口按文件签名识别格式，不依赖扩展名。`SourceImage.pixels` 为非空二维 `CV_8UC1`、0～255、左上原点、x 向右、y 向下；内存调用方须自行遵守方向契约。`cv::Mat` 可以带行跨度，调用不要求整幅连续存储。

| 格式 | 支持范围与解释 |
|---|---|
| PNG | 无透明度的 8 位单通道灰度，含交错。保留样本值；pHYs 米单位转 DPI；读取 iCCP。带 eXIf 当前拒绝，gamma/sRGB 不改变本模式灰度 |
| BMP | Windows V3/V4/V5，8 位索引、BI_RGB 无压缩。调色板须逐项 R=G=B，索引展开为实际灰度；支持上下两种存行方向、V5 嵌入 ICC，拒绝外链 profile |
| TIFF | 单页、条带式、8 位无符号单样本，支持 WhiteIsZero/BlackIsZero、全部八种方向。WhiteIsZero 取反，方向归一；压缩交由 libtiff 解码，已验收未压缩、Deflate 和 LZW |
| JPEG | 8 位单通道 JPEG，顺序或渐进式；彩色 JPEG 由 RGB 入口处理。保存 APP2 ICC，按 EXIF IFD0 方向 1～8 归一；EXIF 有效物理 DPI 优先于 JFIF，旋转换轴时密度换轴；损坏警告不静默修复 |

彩色、透明度、其他位深、平铺或多页 TIFF 不在当前模式范围。libtiff 最低 4.5，错误状态归属于每个文件句柄，损坏的方向标签不能静默当作默认方向。

`metadata` 保存格式、原方向、可选源 DPI 和 ICC 原始字节。DPI 沿归一后的轴，TIFF 方向 5～8 交换横纵 DPI；无单位时保持为空。CLI 报告这些信息，但目标 DPI 取本次作业参数，ICC 目前仅提取与传递。后续颜色变换须显式定义颜色模型和源/目标 profile。

## 设备网格与重采样

不指定毫米尺寸时保持输入宽高。指定时宽高必须成对、有限且为正数，两轴独立计算：

```text
pixels = round(millimeters × dpi / 25.4)
actual_mm = pixels × 25.4 / dpi
```

正数半格向上取整，结果须在 1～INT_MAX 内；紧邻边界遵循双精度计算结果。25.4×25.4 mm 配合 600×1800 DPI 得到 600×1800 格。程序映射整张源图到指定矩形，保持宽高比需要调用方先选定相应矩形。

`resampleGray32` 先提升为 `CV_32FC1`，横纵分别缩放：缩小用 INTER_AREA 面积平均，放大用 INTER_LINEAR 像素中心插值并沿用边缘像素。一轴放大、一轴缩小也分别选滤波。最后收回理论范围 0～255，消除纯白非整数缩放的微小浮点越界。

固定网格和权重时，重采样可记为 `gᵣ=A g`，实现不构造巨型 A。这里平均的是当前模式定义的原始灰度；彩色应先约定工作空间再重采样。几何阶段当前整幅处理。

2026-12-11 起，几何之后的归一化、曲线、选码和写出按条带同步消费：raw 工作集最多 256 行 / 8 MiB，至少容纳一整行；不再保留整幅设备码 Mat。ordered8x8 使用 `{0,y}` 全局原点，仍保留原有 float 舍入、严格大于阈值和稀疏档位语义。等距完整档位支持 SIMD，大区域按行并行；调用方可通过 `cv::setNumThreads` 控制 OpenCV 线程数。几何及输入解码尚未流式化，性能和验证记录见[输出优化验收](validation.md#raw-打包与条带输出优化2026-12-11)。

2026-12-10 与彩色几何共用 `GeometrySettings.h`、`resolveDeviceSize` 和轴向浮点滤波后，灰度专项重新核对：1/2bpp 的 legacy/ordered8x8 均通过 25.4 mm、720×600 DPI → 720×600 格；显式尺寸与默认源网格均不受源 pHYs 密度影响；半格向上、误差不超过半格、纯白端点和尾部填充正确。非整数缩小/放大另用 Fraction 独立参考检查。未发现原灰度毫米换算错误，legacy 与连续路径的精度约定保持不变。彩色当前选择 ICC 后的连续墨路请求域采样，细节见[架构](rip-architecture.md#彩色物理尺寸与连续墨路重采样已实现)。

## 文件编码与有效档位

`RasterEncoding::bitsPerSample` 只描述每位置每通道的编码位数。`DeviceLevels` 是独立的 `{code, response}` 表，定义允许出现的 raw 整数及其归一化响应。每个码唯一、不能超过编码容量；至少两档，响应有限且从 0 到 1 严格递增。可以不使用全部编码槽，也不要求 raw 码按大小排列。曲线决定请求上限；响应表的平台应先合并为不同的有效响应再进入此接口。

`printModeSpec(mode)` 返回只读默认描述：S01 为 2 位、四档等距；gray1 为 1 位、0/1 两档。`RipJob::levels` 可覆盖档位表但不能擅自改变模式的文件编码。未提供覆盖表时使用默认值；提供空表属于错误。当前 CLI 只提供内置模式和默认档位，覆盖表通过 C++ API 提供。

```cpp
// 文件仍为 2bpp，但本作业只启用 0 和 3，均匀半请求混合这两个 raw 码。
job.mode = prnrip::PrintMode::s01Gray2;
job.levels = prnrip::DeviceLevels{{0, 0}, {3, 1}};
```

| 位深 | 内存语义与通用选码 | 本轮文件输出与后续计划 |
|---|---|---|
| 1 | 两个编码槽；默认码 0/1，响应 0/1 | gray1 已接通、软件验收完成，实机兼容性待确认 |
| 2 | 四个编码槽；默认等距，也支持稀疏/不等距表 | 保留 S01 原有行为与字节基线 |
| 3 | 八个编码槽，档位模型和选码已可描述 | prn_core 不支持 3bpp；需先确认跨字节位序、行起点与尾位规则，再增加独立编解码和黄金字节测试；不能使用整数 `8/bpp` 分组公式 |
| 4 | 十六个编码槽，可只启用其中八档等 | 相邻 Writer 已有 4 位打包；PrnRip 尚无公开 4bpp 输出模式，需匹配头配置、档位表和设备验收 |
| 8 | 256 个编码槽，raw 仍装入 uint8 | 相邻 Writer 已有 8 位写出；完整模式待接入，并须明确是最终档位数据还是交给下游的连续阶调 |

3bpp 的八档也可能通过 4bpp 容器传输；它与真正每格三位的文件是两种编码方案。8bpp 也不等于只需 resize：颜色解释/ICC、分色、校准、限墨、档位映射与格式仍由作业约定决定。若交付连续阶调给下游，则加网由下游承担；只有输入已完全符合目标设备约定时才可能接近简单缩放。

## 两条阶调分支

| 方法 | 顺序与数值约定 |
|---|---|
| `legacy`，默认 | 重采样后统一 convertTo 回 8 位 → 应用极性 → 按最近响应选码；默认 S01 保留原整数公式 `q=(3v+127)/255` |
| `ordered8x8` | 保留浮点灰度 → `grayToTone` 归一化/极性 → `applyToneCurve` → `orderedGray` → raw 码 |

默认 S01 legacy 的四段为 0～42、43～127、128～212、213～255。默认 gray1 分成 0～127 和 128～255 两档。原尺寸入口沿用源像素；缩放时 convertTo 的舍入由 OpenCV 执行，验收参考最近整数、半整数取偶。自定义档位表按归一化响应距离取最近档，等距时选高响应，raw 码只是查表结果。

连续分支 direct 取 `u=g/255`，reverse 取 `u=1−g/255`，以 `CV_32FC1` 保存 0～1 的名义请求。它保留 42.5 等重采样结果直到加网。默认档位的等距响应是软件假设，各档真实滴量与布面颜色须测量。

控制曲线 `v=C(u)` 为分段线性映射，非空至少两点，输入从 0 到 1 严格递增，输出在 0～1 单调不减；允许平台和最大输出小于 1，空曲线为恒等。每段插值：

```text
v = bᵢ + (u−aᵢ)/(aᵢ₊₁−aᵢ) × (bᵢ₊₁−bᵢ)
```

CLI 的 `--tone-curve` 接受两列 CSV，可带 `input,output` 表头、空行、# 整行注释和 CRLF；数值使用句点小数，不接受 NaN/无穷大。legacy 配曲线会报冲突。库调用直接设置 `job.tone.curve`，曲线方向是“希望的请求 → 交给加网的请求”；测量表若方向相反，应先求逆映射。

2bpp 有序加网对每点计算：

```text
s=3v；k=floor(s)；p=s−k
t=(Bayer8[(originY+y)%8][(originX+x)%8]+0.5)/64
q=k+(p>t)
```

Bayer 表包含 0～63 各一次。严格大于才选高档；v=1 时 k=3、p=0，仍为合法码 3。均匀 v=0.5 在完整 8×8 块中得到 32 个码 1 和 32 个码 2；理想名义均值误差界为 1/384，不代表实物色差界限。网屏周期纹和织物相互作用需印样评价。

默认 1bpp 可简化为 `q=(v>t)`，均匀半请求在一个完整网屏上有 32 个码 0 和 32 个码 1，理想平均名义响应误差界为 1/128。非等距响应在 `d_low≤v≤d_high` 内求 `p=(v-d_low)/(d_high-d_low)`，再按 `p>t` 选择对应高档 raw 码；它不是对 raw 整数插值。

`orderedGray(tone, encoding, levels, origin)` 统一处理这些情况。完整等距表使用原码轴 float 运算顺序保持 2bpp 基线；旧 `orderedGray2(tone, origin)` 委托该函数，仍代表默认四级模式。原点是块左上角的全局坐标，必须非负；先分别取模避免溢出。分带/ROI 相位已验收，整条 RIP 仍非流式。既有[交互笔记](ordered8x8-explained.html)和[样例图解](tone-samples-explained.html)继续展示默认 2bpp 情形。

## raw 码与文件边界

输出是每路一个 `CV_8UC1` raw 平面，只使用有效码表中的值。默认 1bpp 元素取 0/1，预览乘 255；默认 2bpp 取 0～3，预览乘 85。自定义非线性码表不能据整数大小推断物理响应。文件布局为“行 → 通道 → 行内打包字节”。

当前两种模式均为 48 字节小端头，signature=0x5555、C=1、reserved0 写该参考模式的编码位深（1 或 2），paperWidth 及其余保留字段为零。此字段不是所有厂商格式通用的可靠位深来源；Reader 验收显式提供位深。gray1 是软件布局约定，不声明目标 S01 或其他机型接受该配置。

横纵 DPI 来自作业，宽高来自目标网格。MSB 优先打包，1bpp 每字节八码，2bpp 四码。单通道行跨度 `B=4×ceil(W×bits/32)`，文件长 `48+H×B`；未使用位与补齐字节为零。计算宽度乘位深前提升 uint64，不能用有效档位数代替 bits。

`PublishPrn` 只做设备头适配和发布，打包复用相邻 `prn_core`。先在输出父目录的临时目录写完并关闭，再通过文件系统的禁止覆盖操作发布，避免并发覆盖；参数错误或写入失败不发布半成品，父目录须已存在。

## 阅读与调用

公共类型与函数位于 `include/prnrip/`。沿 `Rip.cpp` → `geometry/Resample.cpp` → `halftone/GrayTone.cpp` → `calibration/ToneCurve.cpp` → `halftone/OrderedGray2.cpp` → `output/PublishPrn.cpp` 阅读即可串起连续分支。旧 `writeS01Gray2` 委托同一路径，保留既有调用。

```cpp
auto source = prnrip::readImage("gray.tif");
prnrip::RipJob job{prnrip::PrintMode::s01Gray2, 600, 600,
                  prnrip::Polarity::direct};
job.physicalSize = prnrip::PhysicalSize{100, 160}; // 可留空，保持源网格
job.tone.halftone = prnrip::HalftoneMethod::ordered8x8;
job.tone.curve = {{0,0}, {0.5f,0.25f}, {1,1}}; // 软件演示，可留空
prnrip::writePrn(source, job, "new-output.prn");
```

改用 `job.mode=prnrip::PrintMode::gray1` 且不覆盖 levels，即使用默认二值响应。函数 `quantizeNearest` 和 `orderedGray` 也可直接接收已归一化的内存请求，无须文件输入。

示例需包含 `prnrip/ImageReader.h` 和 `prnrip/Rip.h`。文件读取链接 `prnrip_io`，执行作业链接 `prnrip_core`；已有内存图像可只使用核心。异常由 CLI 边界转换为错误退出码。完整验证范围见[统一验收](validation.md)。

后续扩展此流水线时，为批量/条带执行和可替换 GPU 后端保留边界，明确坐标、邻域、数值语义与内存生命周期；避免将每个阶段都固定为 CPU 往返拷贝。当前输入与几何仍为 CPU 整幅路径，几何后的选码和写出已按条带消费；CUDA 暂不实现，具体约束见[架构中的 GPU 规划](rip-architecture.md#gpu-后端与模块化流水线规划)。
