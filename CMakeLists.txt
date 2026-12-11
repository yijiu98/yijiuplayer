cmake_minimum_required(VERSION 3.16)

project(yijiuplayer VERSION 0.2.0 LANGUAGES CXX)

# ===================== 打包信息（发布 deb 前请修改）=====================
set(YIJIUPLAYER_MAINTAINER "yijiu98 <yijiu98@gmail.com>"
    CACHE STRING "deb 包维护者信息，格式：姓名 <邮箱>")
set(YIJIUPLAYER_HOMEPAGE "https://github.com/yijiu98/yijiuplayer"
    CACHE STRING "项目主页")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# 可执行文件统一输出到 build/bin
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets DBus Svg)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets DBus Svg)
if(QT_VERSION_MAJOR EQUAL 6)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS OpenGLWidgets)
endif()

find_package(PkgConfig REQUIRED)

# libmpv：优先使用系统安装的 libmpv-dev；
# 没找到时回退到仓库内免 root 的本地提取（.deps/，见 README），
# 这样 Qt Creator 等 IDE 直接打开工程也能完成配置
pkg_check_modules(MPV QUIET IMPORTED_TARGET mpv)
if(NOT MPV_FOUND)
    set(_local_mpv_pc "${CMAKE_CURRENT_SOURCE_DIR}/.deps/local/lib/pkgconfig")
    if(EXISTS "${_local_mpv_pc}/mpv.pc")
        set(ENV{PKG_CONFIG_PATH} "${_local_mpv_pc}:$ENV{PKG_CONFIG_PATH}")
        pkg_check_modules(MPV IMPORTED_TARGET mpv)
    endif()
endif()
if(NOT MPV_FOUND)
    message(FATAL_ERROR
        "未找到 libmpv 开发文件。\n"
        "请安装：sudo apt install libmpv-dev\n"
        "或按 README 中的说明准备 .deps 免安装提取。")
endif()

add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

include(cmake/Packaging.cmake)
