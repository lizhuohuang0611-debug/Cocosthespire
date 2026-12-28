# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置消息和发现报文的编解码测试。
# 调用关系：cts_protocol_tests 使用 cts_protocol 并注册到 CTest。
# 说    明：测试入口汇总两类编解码用例的结果。
# ***************************************************************************
add_executable(cts_protocol_tests
  TestMain.cpp
  TestSupport.h
  ProtocolCodecTests.cpp
  DiscoveryCodecTests.cpp
)

target_link_libraries(cts_protocol_tests PRIVATE cts_protocol)

add_test(NAME cts_protocol_tests COMMAND cts_protocol_tests)
