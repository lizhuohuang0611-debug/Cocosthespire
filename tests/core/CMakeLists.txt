add_executable(cts_core_tests
    TestMain.cpp
    TestSupport.h
)

target_link_libraries(cts_core_tests PRIVATE
    cts_core
)

add_test(
    NAME cts_core_tests
    COMMAND cts_core_tests
)