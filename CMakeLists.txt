cmake_minimum_required(VERSION 3.20)
project(PrnRip VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# CTest 的 BUILD_TESTING 控制本项目验收程序；关闭时只构建库与 CLI。
include(CTest)

set(PRN_ANALYSIS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../PrnAnalysis" CACHE PATH
    "PrnAnalysis source tree containing prn_core")
# 相邻 PrnAnalysis 提供 PRN 文件层。用函数作用域关闭它的 GUI 和测试，
# 使这里的 BUILD_TESTING 仍可独立控制 PrnRip 的验收程序。
# CoreProcessingModule 默认路径留空；显式配置了该缓存项时沿用调用方的选择。
function(add_prn_core)
    if(NOT EXISTS "${PRN_ANALYSIS_DIR}/include/prn_core/PrnWriter.h")
        message(FATAL_ERROR "Set PRN_ANALYSIS_DIR to the PrnAnalysis source directory")
    endif()
    set(BUILD_TESTING OFF)
    set(PRN_ENABLE_GUI OFF)
    set(CORE_PROCESSING_MODULE_DIR "" CACHE PATH "Optional warp dependency of PrnAnalysis")
    add_subdirectory("${PRN_ANALYSIS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/PrnAnalysis" EXCLUDE_FROM_ALL)
endfunction()

# OpenCV 为像素容器及测试提供支持，PNG/TIFF/JPEG 负责带元数据的格式解码。
# TIFF 4.5 起提供本项目使用的逐句柄错误回调，错误状态可归属于各自输入文件。
find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc imgcodecs)
find_package(PNG REQUIRED)
find_package(TIFF 4.5 REQUIRED)
find_package(JPEG REQUIRED)
add_prn_core()
option(PRNRIP_ENABLE_COLOR "Build RGB to continuous CMYK support" ON)
# 可供程序使用的 ICC 统一放资源目录；固定数值参考仍归测试目录。
set(PRNRIP_ICC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resource/icc")
set(PRNRIP_COLOR_REFERENCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/color")
# 正式公开头按职责分组；兼容目录只转发旧平铺路径，CMake 消费者无需立即改旧 include。
set(PRNRIP_PUBLIC_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/compat/include")

# 输入库对外返回 SourceImage，把格式库的句柄与头文件留在实现文件中。
add_library(prnrip_io STATIC
    src/input/ImageReader.cpp
    src/input/PngReader.cpp
    src/input/BmpReader.cpp
    src/input/TiffReader.cpp
    src/input/JpegReader.cpp
    src/input/ProfileReader.cpp
)
target_include_directories(prnrip_io PUBLIC ${PRNRIP_PUBLIC_INCLUDE_DIRS})
target_link_libraries(prnrip_io PUBLIC opencv_core PRIVATE PNG::PNG TIFF::TIFF JPEG::JPEG)

# 核心库接收已解码像素，连接几何、连续阶调、加网与输出，并私有复用相邻 prn_core。
add_library(prnrip_core STATIC
    src/Rip.cpp
    src/GrayRip.cpp
    src/DeviceLevels.cpp
    src/PrintMode.cpp
    src/mode/RasterMode.cpp
    src/mode/ChannelMap.cpp
    src/mode/CmykMode.cpp
    src/geometry/DeviceGrid.cpp
    src/geometry/Resample.cpp
    src/geometry/InkResample.cpp
    src/halftone/GrayQuantizer.cpp
    src/halftone/DeviceQuantizer.cpp
    src/halftone/GrayTone.cpp
    src/halftone/OrderedGray2.cpp
    src/halftone/CmykRaster.cpp
    src/calibration/ToneCurve.cpp
    src/output/PublishPrn.cpp
    src/output/CmykPrn.cpp
)
target_include_directories(prnrip_core PUBLIC ${PRNRIP_PUBLIC_INCLUDE_DIRS})
target_link_libraries(prnrip_core PUBLIC opencv_core PRIVATE prn_core opencv_imgproc)
option(PRNRIP_ENABLE_TONE_SIMD "Enable SIMD uniform ordered halftoning" ON)
if(NOT PRNRIP_ENABLE_TONE_SIMD)
    target_compile_definitions(prnrip_core PRIVATE PRNRIP_DISABLE_TONE_SIMD=1)
endif()

# 手动 Release 性能探针，不加入常规构建或 CTest 的计时断言。
add_executable(prnrip_packing_benchmark EXCLUDE_FROM_ALL tests/packing_benchmark.cpp)
target_include_directories(prnrip_packing_benchmark PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(prnrip_packing_benchmark PRIVATE prnrip_core prn_core)

# JSON 文件层独立于计算核心，公共头不暴露第三方 JSON 类型；不通过网络下载依赖。
find_package(nlohmann_json 3.11 CONFIG REQUIRED)
add_library(prnrip_mode_io STATIC src/mode/RasterModeFile.cpp src/config/JsonConfig.cpp)
target_include_directories(prnrip_mode_io PUBLIC ${PRNRIP_PUBLIC_INCLUDE_DIRS})
target_link_libraries(prnrip_mode_io PUBLIC prnrip_core PRIVATE nlohmann_json::nlohmann_json)

# 上层方案关联模式与 ICC 字节；不引入 CMM 或新像素计算。
add_library(prnrip_preset_io STATIC src/color/CmykPreset.cpp)
target_include_directories(prnrip_preset_io PUBLIC ${PRNRIP_PUBLIC_INCLUDE_DIRS})
target_link_libraries(prnrip_preset_io PUBLIC prnrip_mode_io PRIVATE prnrip_io nlohmann_json::nlohmann_json)

# CLI 只组合输入库与核心库；已有内存图像的程序可直接链接核心库。
add_executable(prnrip app/main.cpp app/GrayCommand.cpp app/ToneCurveFile.cpp app/InspectCommand.cpp app/ModeCommand.cpp)
set_target_properties(prnrip PROPERTIES OUTPUT_NAME "${PROJECT_NAME}")
target_link_libraries(prnrip PRIVATE prnrip_core prnrip_io prn_core prnrip_mode_io nlohmann_json::nlohmann_json)

if(PRNRIP_ENABLE_COLOR)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LCMS2 REQUIRED IMPORTED_TARGET lcms2)
    add_subdirectory(libs/colorcontrol)
    add_library(prnrip_color STATIC
        src/color/ColorSeparation.cpp src/color/SourceProfile.cpp src/color/ColorControlAdapter.cpp)
    target_include_directories(prnrip_color PUBLIC ${PRNRIP_PUBLIC_INCLUDE_DIRS})
    target_link_libraries(prnrip_color PUBLIC opencv_core PRIVATE colorcontrol_core)
    target_sources(prnrip PRIVATE app/CmykCommand.cpp app/PresetCommand.cpp)
    target_link_libraries(prnrip PRIVATE prnrip_color prnrip_preset_io opencv_imgcodecs)
    target_compile_definitions(prnrip PRIVATE PRNRIP_HAS_COLOR=1 PRNRIP_LCMS_VERSION="${LCMS2_VERSION}")
    # 菜单默认使用资源目录中的示例 ICC；绝对路径不依赖运行时工作目录。
    target_compile_definitions(prnrip PRIVATE
        PRNRIP_DEFAULT_PRINTER_ICC="${PRNRIP_ICC_DIR}/cmyk.icc")
endif()

# GUI 为可选演示层，合入唯一产品入口；仅选择 GUI 时初始化图形环境。
option(PRNRIP_BUILD_GUI "Build the Qt color RIP demo" OFF)
if(PRNRIP_BUILD_GUI)
    if(NOT PRNRIP_ENABLE_COLOR)
        message(FATAL_ERROR "PRNRIP_BUILD_GUI requires PRNRIP_ENABLE_COLOR=ON")
    endif()
    find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
    add_library(prnrip_gui_window STATIC app/gui/RipWindow.cpp app/gui/GuiEntry.cpp app/gui/IccDescription.cpp)
    target_include_directories(prnrip_gui_window PUBLIC app/gui)
    # GUI 中文字面量按 UTF-8 编译；不改变后台 CLI 的语言和参数协议。
    target_compile_options(prnrip_gui_window PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_link_libraries(prnrip_gui_window PUBLIC Qt6::Widgets Qt6::Concurrent PRIVATE prnrip_io prn_core nlohmann_json::nlohmann_json PkgConfig::LCMS2)
    target_compile_definitions(prnrip_gui_window PRIVATE PRNRIP_GUI_ICC="${PRNRIP_ICC_DIR}/cmyk.icc")
    target_link_libraries(prnrip PRIVATE prnrip_gui_window)
    target_compile_definitions(prnrip PRIVATE PRNRIP_HAS_GUI=1)
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_executable(prnrip_gui_test tests/gui_acceptance.cpp)
        set_target_properties(prnrip_gui_test PROPERTIES AUTOMOC ON)
        target_link_libraries(prnrip_gui_test PRIVATE prnrip_gui_window Qt6::Test PkgConfig::LCMS2)
        add_dependencies(prnrip_gui_test prnrip)
        target_compile_definitions(prnrip_gui_test PRIVATE PRNRIP_GUI_CLI="$<TARGET_FILE:prnrip>" PRNRIP_TEST_RESOURCE="${CMAKE_CURRENT_SOURCE_DIR}/resource" PRNRIP_TEST_SCREENSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/out/validation/qt-gui")
        add_test(NAME gui.acceptance COMMAND prnrip_gui_test)
        set_tests_properties(gui.acceptance PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        add_executable(prnrip_gui_entry_cycle tests/gui_entry_cycle.cpp)
        target_link_libraries(prnrip_gui_entry_cycle PRIVATE prnrip_gui_window)
        add_test(NAME gui.entry-cycle COMMAND prnrip_gui_entry_cycle)
        set_tests_properties(gui.entry-cycle PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_executable(prnrip_packing_pipeline_client tests/packing_pipeline_client.cpp)
    target_include_directories(prnrip_packing_pipeline_client PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(prnrip_packing_pipeline_client PRIVATE prnrip_core)
    add_test(NAME packing.pipeline COMMAND prnrip_packing_pipeline_client
        "${CMAKE_CURRENT_BINARY_DIR}/packing-pipeline-test")
    add_executable(prnrip_jpeg_client tests/jpeg_client.cpp)
    target_link_libraries(prnrip_jpeg_client PRIVATE prnrip_io JPEG::JPEG opencv_imgcodecs)
    foreach(case IN ITEMS decode metadata reject)
        add_test(NAME jpeg.${case} COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/jpeg_acceptance.py"
            ${case} $<TARGET_FILE:prnrip_jpeg_client> $<TARGET_FILE:prnrip> "${CMAKE_CURRENT_SOURCE_DIR}/resource")
    endforeach()
    if(PRNRIP_ENABLE_COLOR)
        add_test(NAME jpeg.rip COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/jpeg_acceptance.py"
            rip $<TARGET_FILE:prnrip_jpeg_client> $<TARGET_FILE:prnrip> "${CMAKE_CURRENT_SOURCE_DIR}/resource")
    endif()
    add_test(NAME entry.unified COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/unified_entry_acceptance.py" $<TARGET_FILE:prnrip>
        $<BOOL:${PRNRIP_BUILD_GUI}>)
    add_executable(prnrip_preset_client tests/preset_client.cpp)
    target_link_libraries(prnrip_preset_client PRIVATE prnrip_preset_io)
    add_test(NAME preset.memory COMMAND prnrip_preset_client "${CMAKE_CURRENT_SOURCE_DIR}/resource")
    add_executable(prnrip_mode_json_client tests/mode_json_client.cpp)
    target_link_libraries(prnrip_mode_json_client PRIVATE prnrip_mode_io)
    add_test(NAME mode.json.memory COMMAND prnrip_mode_json_client)
    foreach(case IN ITEMS roundtrip reject publication menu)
        add_test(NAME mode.json.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/mode_json_acceptance.py" ${case}
            $<TARGET_FILE:prnrip> "${PRNRIP_ICC_DIR}")
    endforeach()
    if(PRNRIP_ENABLE_COLOR)
        foreach(case IN ITEMS paths reject execution menu)
            add_test(NAME preset.${case} COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/preset_acceptance.py" ${case}
                $<TARGET_FILE:prnrip> "${CMAKE_CURRENT_SOURCE_DIR}/resource")
        endforeach()
        add_test(NAME mode.json.execution COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/mode_json_acceptance.py" execution
            $<TARGET_FILE:prnrip> "${PRNRIP_ICC_DIR}")
    endif()
    add_executable(prnrip_header_compat_client tests/header_compat_client.cpp)
    target_link_libraries(prnrip_header_compat_client PRIVATE prnrip_core)
    add_test(NAME headers.compat COMMAND prnrip_header_compat_client)
    # 模式层只验收元数据与索引，不需要输入图像或 ICC，关闭颜色模块时仍运行。
    add_executable(prnrip_raster_mode_client tests/raster_mode_client.cpp)
    target_link_libraries(prnrip_raster_mode_client PRIVATE prnrip_core)
    foreach(case IN ITEMS defaults mapping reject levels)
        add_test(NAME mode.${case} COMMAND prnrip_raster_mode_client ${case})
    endforeach()
    add_test(NAME prn.inspect COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/prn_inspect_acceptance.py" $<TARGET_FILE:prnrip>)
    add_test(NAME cli.menu COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/menu_acceptance.py" $<TARGET_FILE:prnrip>
        $<BOOL:${PRNRIP_ENABLE_COLOR}> "${PRNRIP_ICC_DIR}")
    if(PRNRIP_ENABLE_COLOR)
        add_executable(prnrip_color_client tests/color_client.cpp)
        target_link_libraries(prnrip_color_client PRIVATE prnrip_color prnrip_io colorcontrol_core)
        add_test(NAME color.memory COMMAND prnrip_color_client
            "${PRNRIP_ICC_DIR}" "${PRNRIP_COLOR_REFERENCE_DIR}")
        add_test(NAME color.alpha COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/alpha_acceptance.py"
        $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_color_probe> $<TARGET_FILE:prnrip_input_probe>
        "${CMAKE_CURRENT_SOURCE_DIR}/resource")
    add_executable(prnrip_color_probe tests/color_probe.cpp)
        target_link_libraries(prnrip_color_probe PRIVATE prnrip_io)
        foreach(case IN ITEMS formats policy reject)
            add_test(NAME color.${case} COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/color_acceptance.py" ${case}
                $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_color_probe>
                "${PRNRIP_COLOR_REFERENCE_DIR}" --icc-dir "${PRNRIP_ICC_DIR}" --unified)
        endforeach()
        foreach(case IN ITEMS golden curves reject order)
            add_test(NAME cmyk.${case} COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/cmyk_prn_acceptance.py" ${case}
                $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_raw_probe>
                "${PRNRIP_ICC_DIR}" "${PRNRIP_COLOR_REFERENCE_DIR}/reference.csv")
        endforeach()
        foreach(case IN ITEMS size resample reject)
            add_test(NAME color.geometry.${case} COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/color_geometry_acceptance.py" ${case}
                $<TARGET_FILE:prnrip> "${PRNRIP_ICC_DIR}"
                "${PRNRIP_COLOR_REFERENCE_DIR}/reference.csv")
        endforeach()
    endif()
    # 连续 CMYK → raw/PRN 不依赖 CMM，因此关闭颜色变换时也验收该数值核心。
    add_executable(prnrip_cmyk_mode_client tests/cmyk_mode_client.cpp)
    target_link_libraries(prnrip_cmyk_mode_client PRIVATE prnrip_core prn_core)
    foreach(case IN ITEMS golden calibration reject)
        add_test(NAME cmyk.mode.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_device_levels.py" $<TARGET_FILE:prnrip_cmyk_mode_client> ${case})
    endforeach()
    add_executable(prnrip_cmyk_raster_client tests/cmyk_raster_client.cpp)
    target_link_libraries(prnrip_cmyk_raster_client PRIVATE prnrip_core prn_core)
    add_test(NAME cmyk.memory COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_device_levels.py" $<TARGET_FILE:prnrip_cmyk_raster_client>)
    add_executable(prnrip_raw_probe tests/raw_probe.cpp)
    target_link_libraries(prnrip_raw_probe PRIVATE prn_core)
    add_executable(prnrip_device_levels_client tests/device_levels_client.cpp)
    target_link_libraries(prnrip_device_levels_client PRIVATE prnrip_core prn_core)
    add_test(NAME binary.memory COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_device_levels.py" $<TARGET_FILE:prnrip_device_levels_client>)
    foreach(case IN ITEMS golden levels curve-geometry reject)
        add_test(NAME binary.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/binary_acceptance.py" ${case}
            $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_raw_probe>)
    endforeach()
    # 三个辅助程序分别检查 Reader 读回、旧内存入口和源图元数据。
    add_executable(prnrip_readback tests/readback.cpp)
    target_link_libraries(prnrip_readback PRIVATE prn_core opencv_imgcodecs)
    add_executable(prnrip_core_client tests/core_client.cpp)
    target_link_libraries(prnrip_core_client PRIVATE prnrip_core)
    add_executable(prnrip_input_probe tests/input_probe.cpp)
    target_link_libraries(prnrip_input_probe PRIVATE prnrip_io)
    # 阶调验收先观察连续请求和曲线，再独立解包 CLI 输出并检查固定网屏。
    add_executable(prnrip_tone_client tests/tone_client.cpp)
    target_link_libraries(prnrip_tone_client PRIVATE prnrip_core)
    add_test(NAME tone.memory COMMAND prnrip_tone_client)
    foreach(case IN ITEMS levels curve fractional reject)
        add_test(NAME tone.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/halftone_acceptance.py" ${case}
            $<TARGET_FILE:prnrip>)
    endforeach()
    # 几何验收使用有理数参考滤波与独立 PRN 解包，检查尺寸、边缘和条纹。
    foreach(case IN ITEMS size identity resample reject audit)
        add_test(NAME geometry.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/geometry_acceptance.py" ${case}
            $<TARGET_FILE:prnrip>)
    endforeach()
    # 输入验收先检查解码像素/元数据，再比较三种文件输入生成的完整 PRN。
    foreach(case IN ITEMS formats metadata orientation reject)
        add_test(NAME input.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/input_acceptance.py" ${case}
            $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_input_probe>)
    endforeach()
    # RIP 验收使用独立写定的预期字节，并覆盖错误输入与并发发布。
    foreach(case IN ITEMS direct reverse ramp reject no-overwrite)
        add_test(NAME rip.${case} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/acceptance.py" ${case}
            $<TARGET_FILE:prnrip> $<TARGET_FILE:prnrip_readback> --core-client $<TARGET_FILE:prnrip_core_client>)
    endforeach()
endif()

# 验收工具不作为产品入口，统一放在单独目录；BUILD_TESTING=OFF 时只生成 PrnRip。
if(BUILD_TESTING)
    get_property(prnrip_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS prnrip_targets)
        get_target_property(target_type ${target} TYPE)
        if(target_type STREQUAL "EXECUTABLE" AND NOT target STREQUAL "prnrip")
            set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests/bin")
        endif()
    endforeach()
endif()
