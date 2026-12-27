add_executable(cts_protocol_tests
    TestMain.cpp
    TestSupport.h
    ProtocolCodecTests.cpp
    DiscoveryCodecTests.cpp
)

target_link_libraries(cts_protocol_tests PRIVATE cts_protocol)

add_test(NAME cts_protocol_tests COMMAND cts_protocol_tests)
