# tests/ —— Qt Test 用例入口，由 CTest 串行调度。
# 每个用例是独立可执行文件，避免测试之间共享进程状态。

find_package(Qt6 REQUIRED COMPONENTS Test)

# 纯 C++ 监听和实例配置：不链接 Qt 网络库
add_executable(test_tcp_instance test_tcp_instance.cpp)
target_link_libraries(test_tcp_instance PRIVATE gridyard_network gridyard_storage)
add_test(NAME test_tcp_instance COMMAND test_tcp_instance)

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
