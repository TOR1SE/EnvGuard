cmake_minimum_required(VERSION 3.21)
project(EnvGuard VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network Sql Charts Test)

# ---------------------------------------------------------------------------
# 核心库：协议 + 规则引擎（不依赖界面，客户端/模拟器/测试共用）
# ---------------------------------------------------------------------------
add_library(enviro_core STATIC
    src/core/types.h
    src/core/protocol.h
    src/core/protocol.cpp
    src/core/ruleengine.h
    src/core/ruleengine.cpp
)
target_include_directories(enviro_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(enviro_core PUBLIC Qt6::Core)

# ---------------------------------------------------------------------------
# 应用核心：数据引擎（工作线程）+ 通信管理（不依赖界面，便于复用与测试）
# ---------------------------------------------------------------------------
add_library(enviro_app STATIC
    src/data/engine.h
    src/data/engine.cpp
    src/net/devicemanager.h
    src/net/devicemanager.cpp
)
target_link_libraries(enviro_app PUBLIC enviro_core Qt6::Network Qt6::Sql)

add_library(enviro_ui_base STATIC
    src/ui/theme.h
    src/ui/theme.cpp
    src/ui/datacache.h
    src/ui/widgets.h
    src/ui/widgets.cpp
    src/ui/charts.h
    src/ui/charts.cpp
)
target_include_directories(enviro_ui_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(enviro_ui_base PUBLIC enviro_core Qt6::Widgets Qt6::Charts)

# ---------------------------------------------------------------------------
# Qt 桌面客户端
# ---------------------------------------------------------------------------
set(PAGES_SOURCES
    src/ui/overviewpage.h
    src/ui/overviewpage.cpp
    src/ui/roompage.h
    src/ui/roompage.cpp
    src/ui/strategypage.h
    src/ui/strategypage.cpp
    src/ui/alarmpage.h
    src/ui/alarmpage.cpp
    src/ui/historypage.h
    src/ui/historypage.cpp
    src/ui/commpage.h
    src/ui/commpage.cpp
    src/ui/mainwindow.h
    src/ui/mainwindow.cpp
)

add_executable(EnvGuard WIN32
    src/main.cpp
    ${PAGES_SOURCES}
    resources/resources.qrc
)
target_link_libraries(EnvGuard PRIVATE enviro_app enviro_ui_base Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Charts)

# 可选：截图取证驱动（开发/报告用，不参与默认构建）
option(ENVGUARD_BUILD_CAPTURE "Build scripted screenshot capture tool" OFF)
if(ENVGUARD_BUILD_CAPTURE)
    add_executable(EnvGuardCapture
        tools/capture_main.cpp
        ${PAGES_SOURCES}
        resources/resources.qrc
    )
    target_link_libraries(EnvGuardCapture PRIVATE enviro_app enviro_ui_base Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Charts)
endif()

enable_testing()
add_executable(tst_core tests/tst_core.cpp)
target_link_libraries(tst_core PRIVATE enviro_core Qt6::Test)
add_test(NAME tst_core COMMAND tst_core)

# 集成测试：真实 MainWindow + 工作线程引擎 + TCP 假设备 + 界面交互
add_executable(tst_integration
    tests/tst_integration.cpp
    ${PAGES_SOURCES}
    resources/resources.qrc
)
target_link_libraries(tst_integration PRIVATE enviro_app enviro_ui_base Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Charts Qt6::Test)
add_test(NAME tst_integration COMMAND tst_integration)

# ---------------------------------------------------------------------------
# 独立设备模拟器（控制台程序，通过 TCP 向客户端上报模拟数据并响应命令）
# ---------------------------------------------------------------------------
add_executable(EnvSim
    simulator/main.cpp
    simulator/simdevice.h
    simulator/simdevice.cpp
)
target_link_libraries(EnvSim PRIVATE enviro_core Qt6::Network)

# ---------------------------------------------------------------------------
# 构建目录含中文时 AUTOMOC 无法创建 moc 文件：把 autogen 输出改到 ASCII 临时目录
# （Qt Creator 在中文路径下默认会生成含中文的 build-xxx 目录）
# ---------------------------------------------------------------------------
function(fix_autogen_dir target)
    if(NOT TARGET ${target})
        return()
    endif()
    string(REGEX MATCH "[^A-Za-z0-9:/_. +-\\\\]" _non_ascii "${CMAKE_CURRENT_BINARY_DIR}")
    if(_non_ascii)
        set(_tmp "$ENV{TEMP}")
        if(_tmp MATCHES "[^A-Za-z0-9:/_. +-\\\\]" OR _tmp STREQUAL "")
            set(_tmp "C:/Windows/Temp")
        endif()
        string(MD5 _hash "${CMAKE_CURRENT_BINARY_DIR}")
        set_target_properties(${target} PROPERTIES
            AUTOGEN_BUILD_DIR "${_tmp}/envguard_autogen_${_hash}/${target}")
    endif()
endfunction()
fix_autogen_dir(tst_core)
fix_autogen_dir(EnvSim)
fix_autogen_dir(EnvGuard)
fix_autogen_dir(tst_integration)
if(TARGET EnvGuardCapture)
    fix_autogen_dir(EnvGuardCapture)
endif()
