# 核心业务库：除 main.cpp 外的所有代码编译为静态库，
# 供主程序与 tests/ 下的测试共同链接，避免重复维护源文件列表。
add_library(yijiuplayer_core STATIC
    core/directoryscanner.cpp
    core/directoryscanner.h
    core/mprisservice.cpp
    core/mprisservice.h
    core/mpvcontroller.cpp
    core/mpvcontroller.h
    core/mpvwidget.cpp
    core/mpvwidget.h
    core/playlistdocument.h
    core/playlistmodel.cpp
    core/playlistmodel.h
    core/settingscodec.cpp
    core/settingscodec.h
    ui/icons.cpp
    ui/icons.h
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/playlistitemdelegate.cpp
    ui/playlistitemdelegate.h
    ui/playlistpanel.cpp
    ui/playlistpanel.h
    ui/seekslider.cpp
    ui/seekslider.h
    ui/thememanager.cpp
    ui/thememanager.h
    ${CMAKE_SOURCE_DIR}/res/resources.qrc
)

target_include_directories(yijiuplayer_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(yijiuplayer_core PUBLIC
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::DBus
    Qt${QT_VERSION_MAJOR}::Svg
    PkgConfig::MPV
)
if(QT_VERSION_MAJOR EQUAL 6)
    target_link_libraries(yijiuplayer_core PUBLIC Qt6::OpenGLWidgets)
endif()

if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_executable(yijiuplayer main.cpp)
else()
    add_executable(yijiuplayer main.cpp)
endif()

target_link_libraries(yijiuplayer PRIVATE yijiuplayer_core)
