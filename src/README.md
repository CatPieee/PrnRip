# 实现层阅读地图

公开契约在 [include/prnrip](../include/README.md)，实现不把 libpng/libtiff/libjpeg、LittleCMS、JSON 或未来 CUDA 的句柄传给公共调用方。先看输入/输出的颜色含义、数值范围、坐标和生命周期，再看循环。

| 模块 | 调用顺序 | 守住的边界 |
|---|---|---|
| input | ImageReader → 格式Reader → 可选AlphaComposite | 统一方向、RGB顺序和元数据；透明白底策略明确，不做ICC变换 |
| color | SourceProfile → ColorSeparator → ColorControlAdapter | 两份ICC与意图/BPC参与转换；RGB8×257，CMYK16/65535；每线程独立上下文 |
| geometry | DeviceGrid → Resample / InkResample | 毫米与DPI确定全图网格；保留小数，按全局邻域采样；不逐带独立resize |
| calibration | ToneCurve | 目标请求→设备请求，空曲线恒等，单调有效范围；不把示例曲线当实测校准 |
| halftone | GrayTone → 曲线 → OrderedGray2 / CmykRaster | 连续请求与raw分开；保留全局相位，稀疏/逆序有效码不能简化成raw/max |
| mode / config | 内存定义 → PreparedCmykMode；文件层解析JSON | 模式值快照不借用临时配置；逻辑墨色与输出槽位分开；配置层不做图像运算 |
| output | CmykPrn / PublishPrn → 外部prn_core | 只在输出边界排列；消费带后才复用内存；完成关闭后发布，不覆盖目标 |

`Rip.cpp` 连接灰度链；`GrayRip.cpp` 保留原内存入口。彩色作业由 app/CmykCommand.cpp 组合颜色、几何、加网和交付；不要在GUI另写算法。图像容器可共享Mat内存，输入调用期间稳定；异步任务结束前不能释放其引用的资源。

`ParallelRows.h` 只调度独立输出行，沿用OpenCV线程设置；SIMD是同一数学语义下的可选实现。`ToneOperations.h` 的Validated入口是私有快速路径，调用方必须先完成值域/曲线/模式检查；新增公共入口不可绕过校验。

新增功能时：先定义输入/输出与失败条件 → 在 tests 写独立预期 → 修改所属模块 → 检查CLI/GUI适配 → 更新架构/验收。只加能回答“为什么、参数含义、谁负责释放、循环分几步”的注释，不逐句翻译代码。更多墨路、CUDA或异步队列需要自己的能力与生命周期契约，不能只加一个布尔开关。
