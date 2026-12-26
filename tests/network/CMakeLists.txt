add_executable(cts_network_tests
    TestMain.cpp
    TestSupport.h
    FakeBattleCore.h
    FakeBattleCore.cpp
    RoomStateMachineTests.cpp
    BattleSyncTrackerTests.cpp
    SessionIntegrationTests.cpp
    DiscoveryTests.cpp
)

target_link_libraries(cts_network_tests PRIVATE cts_network)

add_test(NAME cts_network_tests COMMAND cts_network_tests)

add_executable(cts_real_network_tests
    ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
    RealCoreTestMain.cpp
    TestSupport.h
    RealCoreIntegrationTests.cpp
    RealCoreAdapterTests.cpp
    RealCoreDiscoveryTests.cpp
)

target_include_directories(cts_real_network_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../core"
)
target_link_libraries(cts_real_network_tests PRIVATE cts_network cts_core cts_protocol)

add_test(NAME cts_real_network_tests COMMAND cts_real_network_tests)
