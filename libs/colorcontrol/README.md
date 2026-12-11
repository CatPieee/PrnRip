# 纳入 PrnRip 的 ColorControl 核心

从相邻 ColorControl 的 `src/core` 纳入 ColorTypes、SimulatedRip 和 VirtualPrinter；不引入其 CLI、实验目录、构建目录或其他资源。原项目源码未修改。来源提交、日期、原文件与参考数据校验值见 [IMPORT.json](IMPORT.json)。后续颜色核心在本目录维护，与原项目同步时按来源记录比较，避免把两个目录视为自动同步的同一份源码。

新增 IccTransform 统一管理内存 profile、每实例 lcms2 context 与 RGB16→CMYK16 批量调用。旧 SimulatedRip 文件路径/单点 API 委托同一内核；VirtualPrinter 保留原实现，供已有 CMYK→Lab 用法使用。整个核心是一个独立 CMake 目标 colorcontrol_core，只依赖 lcms2，不依赖 OpenCV、图像解码和 PRN。

PrnRip 的 src/color 适配此内核；ColorSeparation 公共接口隐藏所有 lcms2 句柄。输入为交错 RGB16、输出交错 CMYK16，均为整数 0～65535，不能把它与浮点 CMYK 百分数格式混用。一个变换实例同步使用，不支持并发调用；各线程使用独立实例。

`tests/data/color/reference.csv` 在合入前由原 SimulatedRip.cpp 生成，覆盖 4096 个 RGB 色点。两份 profile 在本机统一位于 [resource/icc](../../resource/icc/)，由演示程序与回归测试共用，不在测试目录重复保存；迁移未改变文件内容。IMPORT.json 的 `fixture_paths` 给出相对于 PrnRip 根目录的当前路径，`fixtures_sha256` 保留原校验值。原 profile 仅用于软件示例与回归，实际生产应使用匹配的设备 profile。源码仓库不上传二进制 ICC，需按 resource/README.md 单独准备。
