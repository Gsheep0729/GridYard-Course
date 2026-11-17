# client/ —— 客户端可执行目标与 QML 模块。
# 整个客户端注册为 URI cqnu.gridyard.client 的 QML 模块，
# C++ 类型经 QML_ELEMENT / QML_SINGLETON 由构建系统注册，不走手工注册。

qt_add_executable(appGridYard
    main.cpp
)

set(GRIDYARD_CLIENT_CORE_SOURCES
    core/AppController.h
    core/AppController.cpp
)

set(GRIDYARD_CLIENT_QML_FILES
    Main.qml
    ui/BrandRail.qml
    ui/ReceiveSidebar.qml
    ui/WorkspacePanel.qml
    ui/FileTypeIcon.qml
    ui/SettingsCard.qml
    ui/AppSwitch.qml
    ui/Toast.qml
)

set(GRIDYARD_CLIENT_UTIL_FILES
    utils/Style.js
)

set_source_files_properties(utils/Style.js PROPERTIES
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
