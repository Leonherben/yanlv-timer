cmake_minimum_required(VERSION 3.20)
project(YanlvTimer VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

add_compile_definitions(UNICODE _UNICODE YANLV_APP_VERSION_RAW=v${PROJECT_VERSION})

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(BUILD_TESTS "Build test suite" ON)
option(ENABLE_SANITIZERS "Enable ASan and UBSan (Linux/GCC/Clang)" OFF)

# MSVC 静态运行时链接 (/MT)，完全摆脱外部 VC 运行库依赖
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W3>)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/permissive->)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
else()
    # MinGW / GCC / Clang 配置
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wall> $<$<COMPILE_LANGUAGE:CXX>:-Wextra>)
    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_compile_options(-O3)
    endif()
    if(WIN32)
        add_link_options(-static -static-libgcc -static-libstdc++)
        set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -c65001")
    elseif(ENABLE_SANITIZERS)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# 内嵌 SQLite 编译一次并复用到主程序与测试目标
add_library(sqlite3_obj OBJECT src/db/sqlite3.c)

if(WIN32)
    # Windows 原生桌面端源码列表
    set(SOURCES
        $<TARGET_OBJECTS:sqlite3_obj>
        src/db/repository.cpp
        src/core/timer_engine.cpp
        src/core/app_controller.cpp
        src/core/power_listener.cpp
        src/utils/updater.cpp
        src/ui/d2d_renderer.cpp
        src/ui/floating_clock.cpp
        src/ui/quick_start_popup.cpp
        src/ui/break_fullscreen.cpp
        src/ui/management_window.cpp
        src/ui/management_controls.cpp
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

    # 安装与发布配置
    install(TARGETS YanlvTimer DESTINATION .)
    install(DIRECTORY assets DESTINATION .)
else()
    # Linux 原生桌面端配置 (GTK3 + Cairo + Ayatana AppIndicator + libmpv + GIO D-Bus)
    find_package(PkgConfig REQUIRED)
    find_package(Threads REQUIRED)
    pkg_check_modules(GTK3 IMPORTED_TARGET gtk+-3.0)
    pkg_check_modules(AYATANA IMPORTED_TARGET ayatana-appindicator3-0.1)
    pkg_check_modules(MPV IMPORTED_TARGET mpv)
    pkg_check_modules(GIO IMPORTED_TARGET gio-2.0)
    pkg_check_modules(LIBCURL IMPORTED_TARGET libcurl)
    pkg_check_modules(X11 IMPORTED_TARGET x11)

    if(LIBCURL_FOUND)
        add_compile_definitions(YANLV_HAS_CURL)
    endif()
    if(X11_FOUND)
        add_compile_definitions(YANLV_HAS_X11)
    endif()

    option(BUILD_LINUX_GUI "Build Linux GTK3 desktop application" ON)
    if(BUILD_LINUX_GUI AND GTK3_FOUND AND AYATANA_FOUND AND MPV_FOUND AND GIO_FOUND)
        add_executable(YanlvTimer
            $<TARGET_OBJECTS:sqlite3_obj>
            src/db/repository.cpp
            src/core/timer_engine.cpp
            src/core/app_controller.cpp
            src/utils/updater.cpp
            src/linux/power_listener_linux.cpp
            src/linux/hotkey_linux.cpp
            src/linux/tray_icon_gtk.cpp
            src/linux/floating_clock_gtk.cpp
            src/linux/quick_start_gtk.cpp
            src/linux/management_window_gtk.cpp
            src/linux/break_fullscreen_gtk.cpp
            src/linux/main_linux.cpp
        )
        target_link_libraries(YanlvTimer PRIVATE
            PkgConfig::GTK3
            PkgConfig::AYATANA
            PkgConfig::MPV
            PkgConfig::GIO
            Threads::Threads
            ${CMAKE_DL_LIBS}
        )
        if(LIBCURL_FOUND)
            target_link_libraries(YanlvTimer PRIVATE PkgConfig::LIBCURL)
        endif()
        if(X11_FOUND)
            target_link_libraries(YanlvTimer PRIVATE PkgConfig::X11)
        endif()

        install(TARGETS YanlvTimer DESTINATION bin)
        install(DIRECTORY assets DESTINATION share/yanlv-timer)
        install(FILES assets/app_icon.png
                DESTINATION share/icons/hicolor/256x256/apps
                RENAME yanlv-timer.png)
        install(FILES packaging/yanlv-timer.desktop
                DESTINATION share/applications)

        set(CPACK_PACKAGE_NAME "yanlv-timer")
        set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
        set(CPACK_PACKAGE_VENDOR "Leonherben")
        set(CPACK_PACKAGE_CONTACT "Leonherben <https://github.com/Leonherben/yanlv-timer>")
        set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Lightweight cross-platform desktop study focus & break timer")
        set(CPACK_GENERATOR "DEB;TGZ")
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
        set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
        set(CPACK_DEBIAN_PACKAGE_DEPENDS "libgtk-3-0, libayatana-appindicator3-1, libmpv2 | libmpv1, libcurl4, libx11-6")
        set(CPACK_DEBIAN_FILE_NAME "YanlvTimer-${PROJECT_VERSION}-linux-amd64.deb")
        include(CPack)
    endif()
endif()

# 跨平台核心单元测试目标
if(BUILD_TESTS)
    add_executable(test_core
        $<TARGET_OBJECTS:sqlite3_obj>
        src/db/repository.cpp
        src/core/timer_engine.cpp
        src/core/app_controller.cpp
        src/utils/updater.cpp
        tests/test_main.cpp
    )
    if(WIN32)
        target_link_libraries(test_core PRIVATE
            shlwapi
            winhttp
        )
    else()
        find_package(Threads REQUIRED)
        target_link_libraries(test_core PRIVATE
            Threads::Threads
            ${CMAKE_DL_LIBS}
        )
        if(LIBCURL_FOUND)
            target_link_libraries(test_core PRIVATE PkgConfig::LIBCURL)
        endif()
    endif()
endif()
