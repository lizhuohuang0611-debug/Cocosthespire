# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置联机会话、发现及真实核心接入测试。
# 调用关系：将网络测试与真实核心测试分别注册到 CTest。
# 说    明：真实核心测试额外链接核心、内容和协议库。
# ***************************************************************************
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

add_executable(cts_online_session_save_tests
  OnlineSessionSaveTests.cpp
)
target_link_libraries(cts_online_session_save_tests PRIVATE cts_network)
target_compile_features(cts_online_session_save_tests PRIVATE cxx_std_17)
set_target_properties(cts_online_session_save_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_online_session_save_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_online_session_save_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_online_session_save_tests COMMAND cts_online_session_save_tests)
set_tests_properties(cts_online_session_save_tests PROPERTIES TIMEOUT 30)
