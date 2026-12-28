# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置回放静态库及后台写入依赖。
# 调用关系：cts_replays 链接内容、网络、协议及 Threads。
# 说    明：线程依赖用于处理回放写入任务。
# ***************************************************************************
find_package(Threads REQUIRED)
add_library(cts_replays STATIC Replay.cpp)
target_include_directories(cts_replays PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(cts_replays PUBLIC cxx_std_17)
target_link_libraries(cts_replays PUBLIC cts_content cts_network cts_protocol PRIVATE Threads::Threads)
if(MSVC)
  target_compile_options(cts_replays PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_replays PRIVATE -Wall -Wextra -Wpedantic)
endif()
