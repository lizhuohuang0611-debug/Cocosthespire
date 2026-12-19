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
