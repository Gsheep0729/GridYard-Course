# tests/ —— Qt Test 用例入口，由 CTest 串行调度。
# 每个用例是独立可执行文件，避免测试之间共享进程状态。

find_package(Qt6 REQUIRED COMPONENTS Test)

# 历史写入、查询和关闭排空
add_executable(test_transfer_history test_transfer_history.cpp)
target_link_libraries(test_transfer_history PRIVATE gridyard_storage)
add_test(NAME test_transfer_history COMMAND test_transfer_history)
set_tests_properties(test_transfer_history PROPERTIES TIMEOUT 60)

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

# 两个隔离进程经实际控制器接口进行单文件收发
add_executable(test_controller_transfer
    test_controller_transfer.cpp
    ../client/core/AppController.h
    ../client/core/AppController.cpp
)
target_include_directories(test_controller_transfer PRIVATE ${CMAKE_SOURCE_DIR}/client)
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
set_tests_properties(test_app_instances PROPERTIES TIMEOUT 90)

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
