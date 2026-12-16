add_executable(cts_network_tests
    TestMain.cpp
    TestSupport.h
    FakeBattleCore.h
    FakeBattleCore.cpp
    RoomStateMachineTests.cpp
    BattleSyncTrackerTests.cpp
    SessionIntegrationTests.cpp
)

target_link_libraries(cts_network_tests PRIVATE cts_network)

add_test(NAME cts_network_tests COMMAND cts_network_tests)
