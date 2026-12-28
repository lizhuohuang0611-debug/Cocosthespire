# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置内容、联机、存档及回放等集成测试。
# 调用关系：由桌面构建入口引入，按测试目标链接所需模块。
# 说    明：按场景区分被测接口和依赖，使用 CTest 注册入口。
# ***************************************************************************
# P6：真实 A+B+D 集成验收；不依赖 Cocos2d-x 或内部战斗模型。
add_executable(cts_content_network_tests
  ContentNetworkTests.cpp
  ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
  ${CMAKE_SOURCE_DIR}/Classes/Integration/OnlineBattleView.cpp
)
target_link_libraries(cts_content_network_tests PRIVATE cts_content cts_network cts_core cts_protocol)
target_compile_features(cts_content_network_tests PRIVATE cxx_std_17)
set_target_properties(cts_content_network_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_content_network_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_content_network_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_content_network_tests COMMAND cts_content_network_tests)
set_tests_properties(cts_content_network_tests PROPERTIES TIMEOUT 60)

# 卡牌图鉴只读数据层：标签并集、筛选和费用文本，不依赖 Cocos。
add_executable(cts_card_library_tests
  CardLibraryTests.cpp
  ${CMAKE_SOURCE_DIR}/Classes/UI/CardLibraryData.cpp
)
target_include_directories(cts_card_library_tests PRIVATE ${CMAKE_SOURCE_DIR}/Classes)
target_link_libraries(cts_card_library_tests PRIVATE cts_content cts_core)
target_compile_features(cts_card_library_tests PRIVATE cxx_std_17)
set_target_properties(cts_card_library_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_card_library_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_card_library_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_card_library_tests COMMAND cts_card_library_tests)
set_tests_properties(cts_card_library_tests PROPERTIES TIMEOUT 60)

# P6-I3：正式冒险对象与单机 IBattleClient 的集成回归。
add_executable(cts_adventure_client_tests AdventureBattleClientTests.cpp)
target_link_libraries(cts_adventure_client_tests PRIVATE cts_content)
target_compile_features(cts_adventure_client_tests PRIVATE cxx_std_17)
set_target_properties(cts_adventure_client_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_adventure_client_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_adventure_client_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_adventure_client_tests COMMAND cts_adventure_client_tests)
set_tests_properties(cts_adventure_client_tests PROPERTIES TIMEOUT 60)

# P6-I3：以 B 的 AdventureRun 为联机唯一权威的房主适配回归。
add_executable(cts_adventure_online_tests AdventureRunOnlineTests.cpp)
target_link_libraries(cts_adventure_online_tests PRIVATE cts_content cts_network cts_core cts_protocol)
target_compile_features(cts_adventure_online_tests PRIVATE cxx_std_17)
set_target_properties(cts_adventure_online_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_adventure_online_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_adventure_online_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_adventure_online_tests COMMAND cts_adventure_online_tests)
set_tests_properties(cts_adventure_online_tests PROPERTIES TIMEOUT 60)

# 联机大厅：UDP 房间列表、点击加入、准备、手动直连与联机开战/回合同步。
add_executable(cts_online_lobby_tests
  OnlineLobbyTests.cpp
  ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
  ${CMAKE_SOURCE_DIR}/Classes/Integration/OnlineBattleView.cpp
)
target_include_directories(cts_online_lobby_tests PRIVATE ${CMAKE_SOURCE_DIR}/Classes)
target_link_libraries(cts_online_lobby_tests PRIVATE cts_network cts_content cts_core cts_protocol cts_replays)
target_compile_features(cts_online_lobby_tests PRIVATE cxx_std_17)
set_target_properties(cts_online_lobby_tests PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(cts_online_lobby_tests PRIVATE /W4 /utf-8)
else()
  target_compile_options(cts_online_lobby_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME cts_online_lobby_tests COMMAND cts_online_lobby_tests)
set_tests_properties(cts_online_lobby_tests PROPERTIES TIMEOUT 60)

if(CTS_BUILD_GAME AND WIN32 AND MSVC)
  add_executable(cts_solo_room_save_tests
    SoloRoomSaveTests.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/RunHistory.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/ReplayLocal.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/AdventureSave.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/GameSession.cpp
  )
  target_include_directories(cts_solo_room_save_tests PRIVATE ${CMAKE_SOURCE_DIR}/Classes "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(cts_solo_room_save_tests PRIVATE cts_content cts_replays cocos2d)
  target_compile_features(cts_solo_room_save_tests PRIVATE cxx_std_17)
  target_compile_options(cts_solo_room_save_tests PRIVATE /utf-8)
  add_dependencies(cts_solo_room_save_tests CocosTheSpire)
  add_test(NAME cts_solo_room_save_tests
           COMMAND cts_solo_room_save_tests "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(cts_solo_room_save_tests PROPERTIES TIMEOUT 60
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:CocosTheSpire>")
  add_executable(cts_tutorial_run_tests
    TutorialRunTests.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/RunHistory.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/ReplayLocal.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/AdventureSave.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/GameSession.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/TutorialController.cpp
  )
  target_include_directories(cts_tutorial_run_tests PRIVATE ${CMAKE_SOURCE_DIR}/Classes "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(cts_tutorial_run_tests PRIVATE cts_content cts_replays cocos2d)
  target_compile_features(cts_tutorial_run_tests PRIVATE cxx_std_17)
  target_compile_options(cts_tutorial_run_tests PRIVATE /utf-8)
  add_dependencies(cts_tutorial_run_tests CocosTheSpire)
  add_test(NAME cts_tutorial_run_tests COMMAND cts_tutorial_run_tests "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(cts_tutorial_run_tests PROPERTIES TIMEOUT 60
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:CocosTheSpire>")
  add_executable(cts_replay_history_tests
    ReplayHistoryTests.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/RunHistory.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/ReplayLocal.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/AdventureSave.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/BattleFacadeAdapter.cpp
    ${CMAKE_SOURCE_DIR}/Classes/Common/GameSession.cpp
  )
  target_include_directories(cts_replay_history_tests PRIVATE ${CMAKE_SOURCE_DIR}/Classes "${CMAKE_BINARY_DIR}/generated")
  target_link_libraries(cts_replay_history_tests PRIVATE cts_replays cocos2d)
  target_compile_options(cts_replay_history_tests PRIVATE /utf-8)
  add_dependencies(cts_replay_history_tests CocosTheSpire)
  add_test(NAME cts_replay_history_tests COMMAND cts_replay_history_tests "${CMAKE_CURRENT_BINARY_DIR}")
  set_tests_properties(cts_replay_history_tests PROPERTIES TIMEOUT 60
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:CocosTheSpire>")
endif()

foreach(name IN ITEMS ReplayAuthority ReplayRecords ReplayController)
  string(REPLACE "Replay" "Replay_" test_suffix "${name}")
  string(TOLOWER "${test_suffix}" test_suffix)
  set(test_target "cts_${test_suffix}_tests")
  add_executable(${test_target} "${name}Tests.cpp")
  target_link_libraries(${test_target} PRIVATE cts_replays)
  if(MSVC)
    target_compile_options(${test_target} PRIVATE /utf-8)
  endif()
  add_test(NAME ${test_target} COMMAND ${test_target})
  set_tests_properties(${test_target} PROPERTIES TIMEOUT 60)
endforeach()
