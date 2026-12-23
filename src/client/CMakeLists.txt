# client/ —— 客户端可执行目标与 QML 模块。
# 整个客户端注册为 URI cqnu.gridyard.client 的 QML 模块，
# C++ 类型经 QML_ELEMENT / QML_SINGLETON 由构建系统注册，不走手工注册。

qt_add_executable(appGridYard
    main.cpp
)

set(GRIDYARD_CLIENT_CORE_SOURCES
    core/AppController.h
    core/AppController.cpp
    core/FileWorker.h
    core/FileWorker.cpp
    core/StorageWorker.h
    core/StorageWorker.cpp
    core/TransferWorker.h
    core/TransferWorker.cpp
)

set(GRIDYARD_CLIENT_QML_FILES
    Main.qml
    ui/Sidebar.qml
    ui/PeerListView.qml
    ui/DeviceCard.qml
    ui/AddDeviceDialog.qml
    ui/HomePlaceholder.qml
    ui/EmptyState.qml
    ui/DeviceSessionView.qml
    ui/TransferTaskCard.qml
    ui/SettingsDialog.qml
    ui/HistoryDialog.qml
    ui/AcceptDialog.qml
    ui/DialogHeader.qml
    ui/GlyphIcon.qml
    ui/FileTypeIcon.qml
    ui/SettingsCard.qml
    ui/AppSwitch.qml
    ui/Toast.qml
    ui/InstanceNotice.qml
    ui/InstanceManagerDialog.qml
)

set(GRIDYARD_CLIENT_UTIL_FILES
    utils/Style.js
    utils/FormatUtils.js
)

set_source_files_properties(utils/Style.js utils/FormatUtils.js PROPERTIES
    QT_QML_SKIP_QMLDIR_ENTRY TRUE
)

qt_add_qml_module(appGridYard
    URI         "cqnu.gridyard.client"
    VERSION     1.0

    SOURCES
        ${GRIDYARD_CLIENT_CORE_SOURCES}

    QML_FILES
        ${GRIDYARD_CLIENT_QML_FILES}
        ${GRIDYARD_CLIENT_UTIL_FILES}

    RESOURCES
        icons/folder.svg
        icons/file-archive.svg
        icons/file-audio.svg
        icons/file-code.svg
        icons/file-document.svg
        icons/file-executable.svg
        icons/file-generic.svg
        icons/file-image.svg
        icons/file-video.svg
        icons/gridyard.png
        icons/gridyard-light.svg
        icons/gridyard-dark.svg
        icons/gridyard-mono.svg
        icons/icon-close.svg
        icons/icon-plus.svg
        icons/icon-ellipsis.svg
        icons/icon-chevron-down.svg
        icons/icon-chevron-right.svg
        icons/icon-history.svg
        icons/icon-clear.svg
)

target_compile_features(appGridYard PRIVATE cxx_std_23)

target_link_libraries(appGridYard PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    gridyard_core
    gridyard_network
)

target_include_directories(appGridYard PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_SOURCE_DIR}/core
)

include(GNUInstallDirs)

install(TARGETS appGridYard
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/gridyard.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/gridyard.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
)
foreach(GRIDYARD_ICON_SIZE 16 24 32 48 64 128)
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/hicolor/${GRIDYARD_ICON_SIZE}x${GRIDYARD_ICON_SIZE}/apps/gridyard.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${GRIDYARD_ICON_SIZE}x${GRIDYARD_ICON_SIZE}/apps
    )
endforeach()
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/gridyard-light.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    RENAME gridyard.svg
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/gridyard-symbolic.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps
)
install(FILES ${CMAKE_SOURCE_DIR}/../LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/gridyard
)
install(FILES ${CMAKE_SOURCE_DIR}/../third_party/asio/LICENSE_1_0.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/gridyard
    RENAME BOOST_LICENSE_1_0.txt
)
