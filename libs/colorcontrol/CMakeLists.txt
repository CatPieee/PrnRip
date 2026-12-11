# 只纳入原项目颜色核心，不引入实验程序、CLI 和独立测试工程。
add_library(colorcontrol_core STATIC src/IccTransform.cpp src/SimulatedRip.cpp src/VirtualPrinter.cpp)
target_include_directories(colorcontrol_core PUBLIC include)
target_link_libraries(colorcontrol_core PUBLIC PkgConfig::LCMS2)
