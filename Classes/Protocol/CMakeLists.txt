# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：将通信消息和发现报文编解码实现编入 cts_protocol。
# 调用关系：网络库和协议测试使用此目标。
# 说    明：通信值类型与字节读写接口由协议库提供。
# ***************************************************************************
# 构建独立于引擎和套接字的协议编解码静态库。
add_library(cts_protocol STATIC
  WireTypes.h
  BinaryReader.h
  BinaryReader.cpp
  BinaryWriter.h
  BinaryWriter.cpp
  Codec.h
  Codec.cpp
  DiscoveryTypes.h
  DiscoveryCodec.h
  DiscoveryCodec.cpp
)

target_include_directories(cts_protocol PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_features(cts_protocol PUBLIC cxx_std_17)
set_target_properties(cts_protocol PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
  target_compile_options(cts_protocol PUBLIC /utf-8)
  target_compile_options(cts_protocol PRIVATE /W4)
else()
  target_compile_options(cts_protocol PRIVATE -Wall -Wextra -Wpedantic)
endif()
