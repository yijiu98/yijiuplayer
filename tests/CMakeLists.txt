function(add_yijiuplayer_test target source)
    if(QT_VERSION_MAJOR EQUAL 6)
        qt_add_executable(${target} ${source})
    else()
        add_executable(${target} ${source})
    endif()
    target_link_libraries(${target} PRIVATE
        yijiuplayer_core
        Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

add_yijiuplayer_test(playlistmodel_test playlistmodel_test.cpp)
add_yijiuplayer_test(settingscodec_test settingscodec_test.cpp)
add_yijiuplayer_test(mprisservice_test mprisservice_test.cpp)
add_yijiuplayer_test(mainwindow_test mainwindow_test.cpp)
add_yijiuplayer_test(uicomponents_test uicomponents_test.cpp)
