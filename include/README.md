# 公开 C++ 接口导航

根目录 `prnrip/` 保留三个常用入口，细分类型按职责放入子目录。这里只整理路径，命名空间、类型、函数签名和数值行为保持不变。

| 位置 | 先看哪些文件 | 职责 |
|---|---|---|
| [prnrip/Rip.h](prnrip/Rip.h) | writePrn | 灰度作业整链调用 |
| [prnrip/ColorSeparation.h](prnrip/ColorSeparation.h) | ColorSeparator | RGB → 连续 CMYK 的 ICC 上下文 |
| [prnrip/CmykRip.h](prnrip/CmykRip.h) | CmykRipJob、CmykRaster、writeCmykPrn | 四墨数值与输出接口 |
| [image/](prnrip/image/) | ImageReader、SourceImage、ContinuousInkImage | 输入、元数据与阶段间图像容器 |
| [color/](prnrip/color/) | ColorSettings、ProfileReader、CmykPreset | ICC 配置、profile 读取与最小方案资源关联 |
| [geometry/](prnrip/geometry/) | GeometrySettings、DeviceGrid、InkGeometry | 毫米/DPI、目标网格、连续墨路重采样 |
| [mode/](prnrip/mode/) | RasterMode、ChannelMap、CmykMode、RasterModeFile；RasterEncoding、DeviceLevels | 栅格模式、编码、有效档位及输出槽位映射；PrintMode 保留旧灰度枚举 |
| [tone/](prnrip/tone/) | GrayTone、ToneCurve、ToneSettings、Halftone | 连续阶调、曲线与选码/加网 |
| [gray/](prnrip/gray/) | RipJob、GrayRip | 当前灰度作业参数和首版兼容调用 |

新代码使用正式分组路径，例如：

```cpp
#include "prnrip/Rip.h"
#include "prnrip/image/ImageReader.h"
#include "prnrip/mode/CmykMode.h"
```

当前有 25 个正式头文件，根目录仅三个入口，其余 22 个归入六组。小文件承载独立的数据契约，不为减少数量把所有配置合成一个大头文件。解码器、LittleCMS/CUDA 实现细节继续留在 src 或独立内核。

## 旧路径兼容

旧 `#include "prnrip/RasterMode.h"` 等 20 个平铺路径由 [compat/include/prnrip](../compat/include/prnrip/) 中的短转发头保留。通过 CMake 链接 prnrip_core、prnrip_io、prnrip_color 会自动获得正式和兼容两条搜索路径；项目自身源码与新示例使用正式路径。

自行调用编译器、未通过上述 CMake 目标传递路径的消费者：新路径使用 `-I<项目>/include`；继续使用旧平铺路径时需同时增加 `-I<项目>/compat/include`。旧文档中的物理磁盘位置已更新，新旧路径混用由 `headers.compat` 验收。兼容目录不复制声明或实现，不在本次整理中移除。

函数与参数的阅读顺序见[项目 README](../README.md)，整体阶段与 GPU 边界见[架构](../docs/rip-architecture.md)。

JSON 文件调用方包含 `prnrip/mode/RasterModeFile.h`，链接独立目标 `prnrip_mode_io`。它负责 UTF-8/schema/文件读写，nlohmann JSON 仅为私有实现依赖；`prnrip_core` 的数值计算不依赖 JSON。接口提供 parse/serialize 和 read/write 两层，读取的模式再交给 PreparedCmykMode 检查执行能力。

输出 ICC 方案调用方包含 `prnrip/color/CmykPreset.h`，链接 `prnrip_preset_io`；文件层一次读入模式与 ICC 字节，不持有 CMM 或 GPU 资源。真正执行前仍须由 PreparedCmykMode 和 ColorSeparator 校验能力。
