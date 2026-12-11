# PrnRip 文档导航

当前已具备灰度1/2bpp与四墨2bpp的软件参考RIP，以及统一CLI/中文Qt演示窗口；PNG/TIFF支持范围内的透明输入合成白底。尚未验证实际驱动、板卡、喷头和布面颜色。完成状态以架构页为准，避免把历史实验当作当前产品能力。

| 阅读顺序 | 入口 | 看完应能回答 |
|---|---|---|
| 1 | [项目 README](../README.md) | 如何构建、运行、准备本地ICC/素材？源码仓库缺少什么外部条件？ |
| 2 | [学习与演示首页](learning/index.html) | 如何向协作者解释像素、ICC、连续请求、设备码和PRN？ |
| 3 | [RIP 总览教学](learning/rip-walkthrough.html) | 灰度和彩色的流程差别是什么？两份ICC何时使用？每一步对应哪个类？ |
| 4 | [ordered8x8 交互笔记](learning/ordered8x8-explained.html) | 连续请求、曲线、Bayer阈值如何变成有效码？ |
| 5 | [阶调样例图解](learning/tone-samples-explained.html) | legacy、ordered8x8、curve的差别以及区域均值如何解释？ |
| 6 | [数学模型](textile-inkjet-rip-model.md) | 用张量/算子完整表达RIP，哪些运算线性，哪些非线性？ |
| 7 | [架构与当前进度](rip-architecture.md) | 两条带完成标记的流程图、模块、数据契约、GPU预留和下一步 |
| 8 | [灰度实现](gray-pipeline.md) | 极性、毫米/DPI、有效档位、1/2bpp与未来编码边界 |
| 9 | [验收与设备对照](validation.md) | 如何独立证明数值/字节正确？商业八墨和我们四墨如何比较？ |

公开头按职责分组，见[接口导航](../include/README.md)。源码阅读按 main → Command → 公开接口 → 对应src；不要从位打包开始猜源图颜色含义。

文档维护约定：仍保留导航、数学、架构、灰度、验收五份主Markdown。当前设计写架构，操作写项目README，验证写validation，教学HTML放learning；不再按每轮聊天新增重复进度文档。CUDA仍是规划，持续CPU开发保留批量、全局坐标、内存归属和可替换后端边界，暂不实现CUDA。

本机另有 neoStampa商业样本与Lena对照HTML，因内嵌素材未纳入源码仓库；相关结论已压缩到验收文档。旧根目录的两份HTML只作兼容跳转，正式学习入口集中在learning。
