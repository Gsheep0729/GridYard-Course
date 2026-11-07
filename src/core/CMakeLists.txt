# 核心业务层与数据层：两个目标都不链接任何 Qt 目标，
# 一旦误引入 Qt 头文件就会在编译期失败，边界不靠约定维持。

add_library(gridyard_storage STATIC
    storage/ReceiveDirectory.h
    storage/ReceiveDirectory.cpp
)
target_compile_features(gridyard_storage PUBLIC cxx_std_23)
target_include_directories(gridyard_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(gridyard_core STATIC
    ReceiveDesk.h
    ReceiveDesk.cpp
)
target_compile_features(gridyard_core PUBLIC cxx_std_23)
target_include_directories(gridyard_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gridyard_core PUBLIC gridyard_storage)
