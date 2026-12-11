# 物理网格与重采样

本模块已接入灰度 `writePrn`、连续颜色 CLI、CMYK PRN CLI 和 `writeCmykPrn(ContinuousInkImage, CmykRipJob, ...)`。`PhysicalSize` 放在公共 `GeometrySettings.h`，灰度和彩色共用 `resolveDeviceSize`。省略毫米时沿用源网格；源 DPI 仅为元数据，不自动决定输出尺寸。

`DeviceGrid.cpp` 负责范围检查与取整，`Resample.cpp` 负责缩小的面积平均、放大的中心线性插值以及两轴处理后的灰度舍入。当前处理整幅灰度图；legacy 路径在重采样后舍入到 8 位，新连续路径保留小数灰度直到加网。量化和加网均发生在重采样之后。

彩色先完成 ICC，再由公共 `resampleContinuousInk` 对有限 0..1 的 `CV_32FC1` 连续墨路逐路滤波，之后执行曲线与加网。几何入口保留名称顺序，不限定四路，不依赖 lcms2；CMYK 加网/输出仍要求恰好 C/M/Y/K。相同尺寸的显式几何调用返回独立内存，CLI 无需缩放时直接保留原结果。重采样入口当前要求完整源图、origin=0；未来条带必须读取正确输入邻域、使用全图坐标，不能分别缩放条带。公共头不引入 CUDA 类型。

测试包含 25.4 mm 与非等轴 DPI、半格向上取整、两轴非整数/混合缩放、端点/行填充、行跨度、输入不变、曲线执行顺序、源密度不隐式改尺寸。灰度新增专项覆盖 1/2bpp 和两种阶调路径。数学与验收记录见[设备网格](../../docs/gray-pipeline.md#设备网格与重采样)和[统一验收](../../docs/validation.md)。
