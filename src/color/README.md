# RGB 到连续 CMYK

已实现独立 prnrip_color：按明确的源 profile 策略准备颜色上下文，复用本项目 libs/colorcontrol 内核进行批量转换，返回四路带全局坐标的浮点请求。当前保持源网格，接口同步执行，支持 ROI/条带；四通道软件参考输出已由 prnrip_core 的 CmykRip 接入，彩色重采样已由 geometry 模块完成；实际板卡墨路与更多墨路模式后续实现。

公开入口见 [ColorSeparation.h](../../include/prnrip/ColorSeparation.h)。SourceProfile 选择源 profile，ColorControlAdapter 负责 RGB8×257、RGB16→CMYK16 和 /65535，ColorSeparation 负责生命周期及区域校验。公共接口不暴露 lcms2 或 CUDA 类型。

[配置、CLI、数据契约和限制](../../docs/rip-architecture.md#rgb-到连续-cmyk已实现) · [核心来源](../../libs/colorcontrol/README.md) · [验收](../../docs/validation.md)

连续请求到 PRN 的接口见 [CmykRip.h](../../include/prnrip/CmykRip.h)：固定逻辑 C/M/Y/K、逐路曲线和档位表、ordered8x8，原点保留以支持局部加网；文件输出只接受完整网格。这里的 ICC 模块不承担加网和文件打包。
