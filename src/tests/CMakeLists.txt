# tests/ —— Qt Test 用例入口，由 CTest 串行调度。
# 每个用例是独立可执行文件，避免测试之间共享进程状态。

find_package(Qt6 REQUIRED COMPONENTS Test)

# 历史写入、查询和关闭排空
add_executable(test_transfer_history test_transfer_history.cpp)
target_link_libraries(test_transfer_history PRIVATE gridyard_storage)
add_test(NAME test_transfer_history COMMAND test_transfer_history)
set_tests_properties(test_transfer_history PROPERTIES TIMEOUT 60)

# 存储排空被阻塞时的进程退出兜底
add_executable(test_shutdown_deadline test_shutdown_deadline.cpp)
target_link_libraries(test_shutdown_deadline PRIVATE gridyard_storage)
add_test(NAME test_shutdown_deadline COMMAND test_shutdown_deadline)
set_tests_properties(test_shutdown_deadline PROPERTIES TIMEOUT 15)

# 分片、粘包与数据块头编解码
add_executable(test_transfer_codec test_transfer_codec.cpp)
target_link_libraries(test_transfer_codec PRIVATE gridyard_core)
add_test(NAME test_transfer_codec COMMAND test_transfer_codec)

# 接收决定、分块检查和保存回执
add_executable(test_receive_session test_receive_session.cpp)
target_link_libraries(test_receive_session PRIVATE gridyard_core)
add_test(NAME test_receive_session COMMAND test_receive_session)

# 单文件发送与接收会话对接
add_executable(test_send_session test_send_session.cpp)
target_link_libraries(test_send_session PRIVATE gridyard_core)
add_test(NAME test_send_session COMMAND test_send_session)

# 真实 TCP 回环上的单文件收发与准入
add_executable(test_transfer_loopback test_transfer_loopback.cpp)
target_link_libraries(test_transfer_loopback PRIVATE gridyard_core)
add_test(NAME test_transfer_loopback COMMAND test_transfer_loopback)
set_tests_properties(test_transfer_loopback PROPERTIES TIMEOUT 120)

# 可控时间下的无进展窗口边界
add_executable(test_transfer_timeout_policy test_transfer_timeout_policy.cpp)
target_link_libraries(test_transfer_timeout_policy PRIVATE gridyard_core)
add_test(NAME test_transfer_timeout_policy COMMAND test_transfer_timeout_policy)

# 真实连接下的无进展超时与等待确认
add_executable(test_transfer_timeout test_transfer_timeout.cpp)
target_link_libraries(test_transfer_timeout PRIVATE gridyard_core)
add_test(NAME test_transfer_timeout COMMAND test_transfer_timeout)
set_tests_properties(test_transfer_timeout PROPERTIES TIMEOUT 30)

# 双端取消、等待确认和取消后的重发
add_executable(test_transfer_cancel test_transfer_cancel.cpp)
target_link_libraries(test_transfer_cancel PRIVATE gridyard_core)
add_test(NAME test_transfer_cancel COMMAND test_transfer_cancel)
set_tests_properties(test_transfer_cancel PROPERTIES TIMEOUT 180)

# 旧出站连接迟到时不接管重发会话
add_executable(test_cancel_stale_connection test_cancel_stale_connection.cpp)
target_link_libraries(test_cancel_stale_connection PRIVATE gridyard_core)
add_test(NAME test_cancel_stale_connection COMMAND test_cancel_stale_connection)
set_tests_properties(test_cancel_stale_connection PROPERTIES TIMEOUT 90)

# 终态回调重入时保留旧历史及新任务
add_executable(test_terminal_reentry test_terminal_reentry.cpp)
target_link_libraries(test_terminal_reentry PRIVATE gridyard_core)
add_test(NAME test_terminal_reentry COMMAND test_terminal_reentry)
set_tests_properties(test_terminal_reentry PROPERTIES TIMEOUT 60)

# 在 GNU 链接器上暂停指定文件大小调用
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_executable(test_history_order test_history_order.cpp)
    target_link_libraries(test_history_order PRIVATE gridyard_core)
    target_link_options(test_history_order PRIVATE
        "LINKER:--wrap=_ZNSt10filesystem9file_sizeERKNS_7__cxx114pathERSt10error_code")
    add_test(NAME test_history_order COMMAND test_history_order)
    set_tests_properties(test_history_order PROPERTIES TIMEOUT 60)
endif()

# 数据队列饱和时保留取消帧空间
add_executable(test_cancel_backpressure test_cancel_backpressure.cpp)
target_link_libraries(test_cancel_backpressure PRIVATE gridyard_core)
add_test(NAME test_cancel_backpressure COMMAND test_cancel_backpressure)
set_tests_properties(test_cancel_backpressure PROPERTIES TIMEOUT 120)

# 两个隔离进程通过回环完成单文件传输
add_executable(test_transfer_process test_transfer_process.cpp)
target_link_libraries(test_transfer_process PRIVATE gridyard_core)
add_test(NAME test_transfer_process COMMAND test_transfer_process)
set_tests_properties(test_transfer_process PROPERTIES TIMEOUT 60)

# TCP 上拒绝错误回执并验证重发
add_executable(test_transfer_receipt test_transfer_receipt.cpp)
target_link_libraries(test_transfer_receipt PRIVATE gridyard_core)
add_test(NAME test_transfer_receipt COMMAND test_transfer_receipt)
set_tests_properties(test_transfer_receipt PROPERTIES TIMEOUT 60)

# 断连和在途停机时清理接收半成品
add_executable(test_transfer_disconnect test_transfer_disconnect.cpp)
target_link_libraries(test_transfer_disconnect PRIVATE gridyard_core)
add_test(NAME test_transfer_disconnect COMMAND test_transfer_disconnect)
set_tests_properties(test_transfer_disconnect PROPERTIES TIMEOUT 60)

# 业务线程繁忙时异步更新后续接收目录
add_executable(test_directory_async test_directory_async.cpp)
target_link_libraries(test_directory_async PRIVATE gridyard_core)
add_test(NAME test_directory_async COMMAND test_directory_async)
set_tests_properties(test_directory_async PROPERTIES TIMEOUT 60)

# 隔离目录中的临时文件写入和同名发布
add_executable(test_incoming_file test_incoming_file.cpp)
target_link_libraries(test_incoming_file PRIVATE gridyard_storage)
add_test(NAME test_incoming_file COMMAND test_incoming_file)

# 纯 C++ 监听和实例配置：不链接 Qt 网络库
add_executable(test_tcp_instance test_tcp_instance.cpp)
target_link_libraries(test_tcp_instance PRIVATE gridyard_network gridyard_storage)
add_test(NAME test_tcp_instance COMMAND test_tcp_instance)

# 监听器的跨线程传输和写队列上限
add_executable(test_listener_transport test_listener_transport.cpp)
target_link_libraries(test_listener_transport PRIVATE gridyard_network)
add_test(NAME test_listener_transport COMMAND test_listener_transport)
set_tests_properties(test_listener_transport PROPERTIES TIMEOUT 30)

# 慢接收端使写队列触顶并验证恢复
add_executable(test_tcp_backpressure test_tcp_backpressure.cpp)
target_link_libraries(test_tcp_backpressure PRIVATE gridyard_network)
add_test(NAME test_tcp_backpressure COMMAND test_tcp_backpressure)
set_tests_properties(test_tcp_backpressure PROPERTIES TIMEOUT 30)

# 两个事件循环通过主动连接交换数据并验证退出后释放端口
add_executable(test_tcp_pair test_tcp_pair.cpp)
target_link_libraries(test_tcp_pair PRIVATE gridyard_network)
add_test(NAME test_tcp_pair COMMAND test_tcp_pair)
set_tests_properties(test_tcp_pair PROPERTIES TIMEOUT 30)

# 非阻塞轮询驱动：归属线程、同步投递、停泵重启与阻塞循环退出
add_executable(test_reactor_poll test_reactor_poll.cpp)
target_link_libraries(test_reactor_poll PRIVATE gridyard_network)
add_test(NAME test_reactor_poll COMMAND test_reactor_poll)
set_tests_properties(test_reactor_poll PROPERTIES TIMEOUT 30)

# 默认接收路径构造：只验证取值，不创建目录
add_executable(test_receive_path test_receive_path.cpp)
target_compile_features(test_receive_path PRIVATE cxx_std_23)
target_link_libraries(test_receive_path PRIVATE gridyard_core Qt6::Test)
add_test(NAME test_receive_path COMMAND test_receive_path)

# 应用启动：版本参数在无显示服务时也要输出并退出 0
add_executable(test_app_launch test_app_launch.cpp)
target_compile_features(test_app_launch PRIVATE cxx_std_23)
target_compile_definitions(test_app_launch PRIVATE
    GRIDYARD_APP_PATH="$<TARGET_FILE:appGridYard>"
    GRIDYARD_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(test_app_launch PRIVATE Qt6::Test)
add_dependencies(test_app_launch appGridYard)
add_test(NAME test_app_launch COMMAND test_app_launch)

# 界面会话的进度与终态保护
add_executable(test_transfer_progress test_transfer_progress.cpp)
target_include_directories(test_transfer_progress PRIVATE ${CMAKE_SOURCE_DIR}/client)
target_link_libraries(test_transfer_progress PRIVATE Qt6::Core)
add_test(NAME test_transfer_progress COMMAND test_transfer_progress)

# 隔离窗口确认返回、在途退出与重启查询
qt_add_executable(test_close_window test_close_window.cpp)
set(close_qml_files Main.qml
    ui/Sidebar.qml ui/PeerListView.qml ui/DeviceCard.qml ui/AddDeviceDialog.qml
    ui/HomePlaceholder.qml ui/EmptyState.qml ui/DeviceSessionView.qml ui/TransferTaskCard.qml
    ui/SettingsDialog.qml ui/HistoryDialog.qml ui/AcceptDialog.qml ui/DialogHeader.qml
    ui/GlyphIcon.qml ui/FileTypeIcon.qml ui/SettingsCard.qml ui/AppSwitch.qml ui/Toast.qml
    ui/InstanceNotice.qml ui/InstanceManagerDialog.qml
    utils/Style.js utils/FormatUtils.js)
set(close_qml_sources)
foreach(file IN LISTS close_qml_files)
    set(source "${CMAKE_SOURCE_DIR}/client/${file}")
    set_source_files_properties("${source}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
    list(APPEND close_qml_sources "${source}")
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/client/utils/Style.js"
    "${CMAKE_SOURCE_DIR}/client/utils/FormatUtils.js"
    PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)
set(close_icons folder.svg file-archive.svg file-audio.svg file-code.svg file-document.svg
    file-executable.svg file-generic.svg file-image.svg file-video.svg
    gridyard.png gridyard-light.svg gridyard-dark.svg gridyard-mono.svg
    icon-close.svg icon-plus.svg icon-ellipsis.svg icon-chevron-down.svg icon-chevron-right.svg
    icon-history.svg icon-clear.svg)
set(close_icon_sources)
foreach(file IN LISTS close_icons)
    set(source "${CMAKE_SOURCE_DIR}/client/icons/${file}")
    set_source_files_properties("${source}" PROPERTIES QT_RESOURCE_ALIAS "icons/${file}")
    list(APPEND close_icon_sources "${source}")
endforeach()
qt_add_qml_module(test_close_window
    URI cqnu.gridyard.client
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/close_window_module"
    SOURCES ../client/core/AppController.h ../client/core/AppController.cpp
            ../client/core/FileWorker.h ../client/core/FileWorker.cpp
            ../client/core/StorageWorker.h ../client/core/StorageWorker.cpp
            ../client/core/TransferWorker.h ../client/core/TransferWorker.cpp
    QML_FILES ${close_qml_sources}
    RESOURCES ${close_icon_sources}
)
target_include_directories(test_close_window PRIVATE ${CMAKE_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/client/core)
target_link_libraries(test_close_window PRIVATE gridyard_core Qt6::Quick Qt6::QuickControls2)
add_test(NAME test_close_window COMMAND test_close_window)
set_tests_properties(test_close_window PROPERTIES TIMEOUT 120)

# 两个隔离进程经实际控制器接口进行单文件收发
add_executable(test_controller_transfer
    test_controller_transfer.cpp
    ../client/core/AppController.h
    ../client/core/AppController.cpp
    ../client/core/FileWorker.h
    ../client/core/FileWorker.cpp
    ../client/core/StorageWorker.h
    ../client/core/StorageWorker.cpp
    ../client/core/TransferWorker.h
    ../client/core/TransferWorker.cpp
)
target_include_directories(test_controller_transfer PRIVATE ${CMAKE_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/client/core)
target_link_libraries(test_controller_transfer PRIVATE gridyard_core Qt6::Quick Qt6::QuickControls2)
add_test(NAME test_controller_transfer COMMAND test_controller_transfer)
set_tests_properties(test_controller_transfer PROPERTIES TIMEOUT 120)

# 已发布文件的回执入队失败及双端历史
add_test(NAME test_receipt_enqueue_failure COMMAND test_controller_transfer --receipt-failure)
set_tests_properties(test_receipt_enqueue_failure PROPERTIES TIMEOUT 120)

# 隔离环境中验证两个产品进程的真实回环连接
add_executable(test_app_instances test_app_instances.cpp)
target_compile_features(test_app_instances PRIVATE cxx_std_23)
target_compile_definitions(test_app_instances PRIVATE GRIDYARD_APP_PATH="$<TARGET_FILE:appGridYard>")
target_link_libraries(test_app_instances PRIVATE Qt6::Core)
add_dependencies(test_app_instances appGridYard)
add_test(NAME test_app_instances COMMAND test_app_instances)
set_tests_properties(test_app_instances PROPERTIES TIMEOUT 150)

# 版本检查脚本正负例：脚本自身与四处声明的一致性
add_executable(test_version_script test_version_script.cpp)
target_compile_features(test_version_script PRIVATE cxx_std_23)
target_compile_definitions(test_version_script PRIVATE
    GRIDYARD_SRC_DIR="${PROJECT_SOURCE_DIR}"
    GRIDYARD_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(test_version_script PRIVATE Qt6::Test)
add_test(NAME test_version_script COMMAND test_version_script)

# 风格守卫脚本正负例：四条防线各造一处违规，再用合规样本确认不误报
add_executable(test_style_script test_style_script.cpp)
target_compile_features(test_style_script PRIVATE cxx_std_23)
target_compile_definitions(test_style_script PRIVATE
    GRIDYARD_SRC_DIR="${PROJECT_SOURCE_DIR}"
)
target_link_libraries(test_style_script PRIVATE Qt6::Test)
add_test(NAME test_style_script COMMAND test_style_script)

# 实例注册表：条目往返、损坏内容丢弃、存活判定、过期清理与请求文件
add_executable(test_instance_registry test_instance_registry.cpp)
target_link_libraries(test_instance_registry PRIVATE gridyard_storage)
add_test(NAME test_instance_registry COMMAND test_instance_registry)
set_tests_properties(test_instance_registry PROPERTIES TIMEOUT 30)

# 实例数据枚举与两级清理边界
add_executable(test_instance_store test_instance_store.cpp)
target_link_libraries(test_instance_store PRIVATE gridyard_storage)
add_test(NAME test_instance_store COMMAND test_instance_store)
set_tests_properties(test_instance_store PROPERTIES TIMEOUT 30)

# 控制器轮询、四条拉起闸门与清空缓存边界：四种模式各自独立进程
qt_add_executable(test_instance_poll test_instance_poll.cpp)
qt_add_qml_module(test_instance_poll
    URI cqnu.gridyard.client
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/poll_module"
    SOURCES ../client/core/AppController.h ../client/core/AppController.cpp
            ../client/core/FileWorker.h ../client/core/FileWorker.cpp
            ../client/core/StorageWorker.h ../client/core/StorageWorker.cpp
            ../client/core/TransferWorker.h ../client/core/TransferWorker.cpp
    QML_FILES ${close_qml_sources}
    RESOURCES ${close_icon_sources}
)
target_include_directories(test_instance_poll PRIVATE ${CMAKE_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/client/core)
target_link_libraries(test_instance_poll PRIVATE gridyard_core Qt6::Quick Qt6::QuickControls2)
add_test(NAME test_instance_poll COMMAND test_instance_poll)
set_tests_properties(test_instance_poll PROPERTIES TIMEOUT 180)

# 会话线程被占住时界面关窗准入与发送校验仍在 50 ms 内返回
qt_add_executable(test_gui_not_blocked test_gui_not_blocked.cpp)
qt_add_qml_module(test_gui_not_blocked
    URI cqnu.gridyard.client
    VERSION 1.0
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gui_not_blocked_module"
    SOURCES ../client/core/AppController.h ../client/core/AppController.cpp
            ../client/core/FileWorker.h ../client/core/FileWorker.cpp
            ../client/core/StorageWorker.h ../client/core/StorageWorker.cpp
            ../client/core/TransferWorker.h ../client/core/TransferWorker.cpp
    QML_FILES ${close_qml_sources}
    RESOURCES ${close_icon_sources}
)
target_include_directories(test_gui_not_blocked PRIVATE ${CMAKE_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/client/core)
target_link_libraries(test_gui_not_blocked PRIVATE gridyard_core Qt6::Quick Qt6::QuickControls2)
add_test(NAME test_gui_not_blocked COMMAND test_gui_not_blocked)
set_tests_properties(test_gui_not_blocked PROPERTIES TIMEOUT 60)

# Worker 线程归属、定时器线程与启动握手超时（超时用例复用界面测试的子进程模式）
add_executable(test_worker_shutdown test_worker_shutdown.cpp)
target_compile_features(test_worker_shutdown PRIVATE cxx_std_23)
target_compile_definitions(test_worker_shutdown PRIVATE
    GRIDYARD_GUI_TEST_PATH="$<TARGET_FILE:test_gui_not_blocked>"
)
target_link_libraries(test_worker_shutdown PRIVATE Qt6::Test)
add_dependencies(test_worker_shutdown test_gui_not_blocked)
add_test(NAME test_worker_shutdown COMMAND test_worker_shutdown)
set_tests_properties(test_worker_shutdown PROPERTIES TIMEOUT 60)

# 轮询驱动与无进展时限接线：无连接零处理、入站产生处理量、边界只终结一次
add_executable(test_transfer_poll_deadline test_transfer_poll_deadline.cpp)
target_link_libraries(test_transfer_poll_deadline PRIVATE gridyard_core)
add_test(NAME test_transfer_poll_deadline COMMAND test_transfer_poll_deadline)
set_tests_properties(test_transfer_poll_deadline PROPERTIES TIMEOUT 30)
