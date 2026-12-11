include(GNUInstallDirs)

install(TARGETS yijiuplayer
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES res/yijiuplayer.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
)
install(FILES res/yijiuplayer.svg
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps
)

# ===================== CPack / deb 打包 =====================
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "yijiuplayer")
set(CPACK_PACKAGE_VENDOR "yijiuplayer")
set(CPACK_PACKAGE_CONTACT "${YIJIUPLAYER_MAINTAINER}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A lightweight video player based on libmpv")
set(CPACK_PACKAGE_HOMEPAGE_URL "${YIJIUPLAYER_HOMEPAGE}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_DEBIAN_PACKAGE_SECTION "video")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)   # 自动分析生成 Depends（需要 dpkg-dev）
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_STRIP_FILES yijiuplayer)
include(CPack)
