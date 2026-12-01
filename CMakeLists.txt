cmake_minimum_required(VERSION 3.20)
project(YanlvTimer VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

add_compile_definitions(UNICODE _UNICODE YANLV_APP_VERSION_RAW=v${PROJECT_VERSION})

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# MSVC 静态运行时链接 (/MT)，完全摆脱外部 VC 运行库依赖
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W3>)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/permissive->)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
else()
    # MinGW / GCC 配置
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra> -O3)
    add_link_options(-static -static-libgcc -static-libstdc++)
    if(WIN32)
        set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -c65001")
    endif()
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# 内嵌 SQLite 编译一次并复用到主程序与测试目标
add_library(sqlite3_obj OBJECT src/db/sqlite3.c)

# 源码列表
set(SOURCES
    $<TARGET_OBJECTS:sqlite3_obj>
    src/db/repository.cpp
    src/core/timer_engine.cpp
    src/core/power_listener.cpp
    src/utils/updater.cpp
    src/ui/d2d_renderer.cpp
    src/ui/floating_clock.cpp
    src/ui/quick_start_popup.cpp
    src/ui/break_fullscreen.cpp
    src/ui/management_window.cpp
    src/ui/modern_menu.cpp
    src/app/tray_icon.cpp
    src/app/main.cpp
    src/app/app.rc
)

add_executable(YanlvTimer WIN32 ${SOURCES})

# 链接 Windows 原生系统库
target_link_libraries(YanlvTimer PRIVATE
    d2d1
    dwrite
    windowscodecs
    comctl32
    comdlg32
    shell32
    ole32
    uuid
    shlwapi
    winhttp
    mf
    mfplat
    mfuuid
    mfreadwrite
    strmiids
    oleaut32
    dwmapi
)

# 单元测试目标
option(BUILD_TESTS "Build test suite" ON)
if(BUILD_TESTS)
    add_executable(test_core
        $<TARGET_OBJECTS:sqlite3_obj>
        src/db/repository.cpp
        src/core/timer_engine.cpp
        src/utils/updater.cpp
        tests/test_main.cpp
    )
    target_link_libraries(test_core PRIVATE
        shlwapi
        winhttp
    )
endif()

# 安装与发布配置
install(TARGETS YanlvTimer DESTINATION .)
install(DIRECTORY assets DESTINATION .)
