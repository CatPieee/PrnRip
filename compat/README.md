# 旧公开头路径兼容

`include/prnrip/` 已按职责整理。这里的 `include/prnrip/*.h` 仅转发原有平铺 include 到正式头，不维护第二份接口。20 个旧路径继续对使用本项目 CMake 库目标的调用方生效；自行设置 include 搜索路径的调用方须加入本目录下的 `include/`。

新代码请使用[公开接口导航](../include/README.md)中的分组路径。三个原有主要入口 Rip.h、CmykRip.h、ColorSeparation.h 保留在正式根目录。兼容层暂不弃用、不移除；若未来发布安装包，须一并处理其导出路径。
