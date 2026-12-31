# 核心业务层与数据层：两个目标都不链接任何 Qt 目标，
# 一旦误引入 Qt 头文件就会在编译期失败，边界不靠约定维持。

find_package(Threads REQUIRED)

add_library(gridyard_storage STATIC
    storage/ReceiveDirectory.h
    storage/ReceiveDirectory.cpp
    storage/InstanceConfig.h
    storage/InstanceConfig.cpp
    storage/InstanceRegistry.h
    storage/InstanceRegistry.cpp
    storage/InstanceStore.h
    storage/InstanceStore.cpp
    storage/StorageBroker.h
    storage/StorageBroker.cpp
    storage/IncomingFile.h
    storage/IncomingFile.cpp
    storage/PicoSha2.h
    storage/sqlite_conn.h
    storage/sqlite_conn.cpp
    storage/sqlite_stmt.h
    storage/sqlite_stmt.cpp
    storage/sqlite_tx.h
    storage/sqlite_tx.cpp
    storage/TransferHistory.h
    storage/TransferHistory.cpp
    storage/ShutdownDeadline.h
)
target_compile_features(gridyard_storage PUBLIC cxx_std_23)
target_include_directories(gridyard_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(gridyard_storage PUBLIC sqlite3_vendor Threads::Threads)

add_library(gridyard_core STATIC
    ReceiveDesk.h
    ReceiveDesk.cpp
    SingleFileRequest.h
    SingleFileRequest.cpp
    ReceiveSession.h
    ReceiveSession.cpp
    SendSession.h
    SendSession.cpp
    TransferService.h
    TransferService.cpp
    TransferTimeout.h
    codec/frame_codec_core.h
    codec/frame_codec_core.cpp
    codec/data_chunk_codec_core.h
    codec/data_chunk_codec_core.cpp
    codec/json_value_core.h
    codec/json_value_core.cpp
    codec/json_writer_detail.h
    codec/transfer_req_parser.h
    codec/transfer_req_parser.cpp
    codec/transfer_req_encoder.h
    codec/transfer_req_encoder.cpp
    codec/transfer_control_parser.h
    codec/transfer_control_parser.cpp
)
target_compile_features(gridyard_core PUBLIC cxx_std_23)
target_include_directories(gridyard_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(gridyard_core PUBLIC gridyard_storage)

add_library(gridyard_network STATIC
    ../shared/net/TcpListener.h
    ../shared/net/TcpListener.cpp
    ../shared/net/core/net_reactor.h
    ../shared/net/core/net_reactor.cpp
    ../shared/net/core/tcp_server_core.h
    ../shared/net/core/tcp_server_core.cpp
    ../shared/net/core/tcp_socket_core.h
    ../shared/net/core/tcp_socket_core.cpp
)
target_compile_features(gridyard_network PUBLIC cxx_std_23)
target_include_directories(gridyard_network PUBLIC ${CMAKE_SOURCE_DIR}/shared/net)
target_include_directories(gridyard_network SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/../third_party/asio/include)
# 随仓的 Boost 头文件只带 GCC 和 MSVC 配置。Clang 直接使用特性探测，
# 仅在网络库和引用其公开头文件的目标上关闭缺失的编译器配置。
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND
   NOT EXISTS "${CMAKE_SOURCE_DIR}/../third_party/asio/include/boost/config/compiler/clang.hpp")
    target_compile_definitions(gridyard_network PUBLIC BOOST_NO_COMPILER_CONFIG)
endif()
target_link_libraries(gridyard_network PUBLIC Threads::Threads)
target_link_libraries(gridyard_core PUBLIC gridyard_network)
if(WIN32)
    target_link_libraries(gridyard_network PUBLIC ws2_32 iphlpapi)
endif()
