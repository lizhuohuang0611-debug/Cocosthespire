# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：组织核心规则、行为和公共契约测试。
# 调用关系：上层启用 BUILD_TESTING 时引入，注册各测试目标。
# 说    明：分组用例共享核心库，跨模块用例另行链接网络及协议库。
# ***************************************************************************
# 使用独立控制台程序，使核心测试不依赖游戏界面。
add_executable(cts_core_tests
  TestMain.cpp
  TestSupport.h
  ModelTests.cpp
)

# P0.3 行为队列及执行器测试。
target_sources(cts_core_tests PRIVATE
  ActionQueueTests.cpp
  ActionExecutorTests.cpp
)

# P0.4：将伤害规则和行为集成测试加入测试程序。
target_sources(cts_core_tests PRIVATE
  DamageTests.cpp
)

# P1：卡牌基础模型与效果解析测试。
target_sources(cts_core_tests PRIVATE
  CardFoundationTests.cpp
)

# P1：完整出牌行为及终局控制测试。
target_sources(cts_core_tests PRIVATE
  PlayCardTests.cpp
)

# P2：普通抽洗及实际出牌的集成检查。
target_sources(cts_core_tests PRIVATE
  DrawTests.cpp
  DrawPlayTests.cpp
)

# 复用正式游戏所链接的同一份核心静态库。
target_link_libraries(cts_core_tests PRIVATE cts_core)

# 向 CTest 注册测试程序，使其能够根据退出状态报告测试结果。
add_test(NAME cts_core_tests COMMAND cts_core_tests)

# CTS_P3_TESTS：P3 回合与格挡模块。
target_sources(cts_core_tests PRIVATE
  TurnTests.cpp
  TurnPlayTests.cpp
)

# CTS_P4_TESTS：P4 状态与触发。
target_sources(cts_core_tests PRIVATE
  StatusTests.cpp
  StatusTurnTests.cpp
)

# CTS_P48_TESTS：P4.8 内容装配与敌人计划。
target_sources(cts_core_tests PRIVATE
  ContentPlanningTests.cpp
)

# CTS_P48B_TESTS：运行时内容规则。
target_sources(cts_core_tests PRIVATE
  RuntimeEffectTests.cpp
)

# CTS_P48C1_TESTS：选择请求规则与测试。
target_sources(cts_core_tests PRIVATE
  ChoiceTests.cpp
)

# P4.8C2：真实选择恢复集成。
target_sources(cts_core_tests PRIVATE ChoiceResumeTests.cpp)

# P5A：通过公开接口进行真实房主集成测试。
target_sources(cts_core_tests PRIVATE BattleSystemTests.cpp)

# P5B：实际事件与客户端回归。
target_sources(cts_core_tests PRIVATE BattleEventTests.cpp BattleClientTests.cpp EventTestRegistry.h)

# P6 缺口回归：纯 Core + 生产网络值类型转换/编解码。
add_executable(cts_gap_tests GapTests.cpp GapRuleTests.cpp)
target_link_libraries(cts_gap_tests PRIVATE cts_core cts_network cts_protocol)
add_test(NAME cts_gap_tests COMMAND cts_gap_tests)

# P6-G2：独立生产核心机制验收。
add_executable(cts_gap2_tests Gap2Tests.cpp)
target_link_libraries(cts_gap2_tests PRIVATE cts_core)
add_test(NAME cts_gap2_tests COMMAND cts_gap2_tests)

# P6-G3：独立生产核心机制验收。
add_executable(cts_gap3_tests Gap3Tests.cpp)
target_link_libraries(cts_gap3_tests PRIVATE cts_core)
add_test(NAME cts_gap3_tests COMMAND cts_gap3_tests)

# P6-G4：独立生产核心机制验收。
add_executable(cts_gap4_tests Gap4Tests.cpp)
target_link_libraries(cts_gap4_tests PRIVATE cts_core)
add_test(NAME cts_gap4_tests COMMAND cts_gap4_tests)

# P6-G4：实际公共入口和协议往返。
add_executable(cts_gap4_public_tests Gap4PublicTests.cpp)
target_link_libraries(cts_gap4_public_tests PRIVATE cts_core cts_network cts_protocol)
add_test(NAME cts_gap4_public_tests COMMAND cts_gap4_public_tests)

# P7-E1：真实房主出牌前置条件。
add_executable(cts_p7_e1_tests P7E1Tests.cpp)
target_link_libraries(cts_p7_e1_tests PRIVATE cts_core)
add_test(NAME cts_p7_e1_tests COMMAND cts_p7_e1_tests)

# P7-K1：固有牌的首手安排。
add_executable(cts_p7_k1_tests P7K1Tests.cpp)
target_link_libraries(cts_p7_k1_tests PRIVATE cts_core)
add_test(NAME cts_p7_k1_tests COMMAND cts_p7_k1_tests)

# P7/P8 核心机制独立验收。
add_executable(cts_p7_selection_tests P7SelectionTests.cpp)
target_link_libraries(cts_p7_selection_tests PRIVATE cts_core)
add_test(NAME cts_p7_selection_tests COMMAND cts_p7_selection_tests)

# P7/P8 核心机制独立验收。
add_executable(cts_p8_m2_tests P8M2Tests.cpp)
target_link_libraries(cts_p8_m2_tests PRIVATE cts_core)
add_test(NAME cts_p8_m2_tests COMMAND cts_p8_m2_tests)

# P8.2 G：动态卡牌实例及可信定义回归。
add_executable(cts_p8_g_tests P8CardMutationTests.cpp)
target_link_libraries(cts_p8_g_tests PRIVATE cts_core cts_network cts_protocol)
add_test(NAME cts_p8_g_tests COMMAND cts_p8_g_tests)

# 费用与实例、逐段攻击、自动出牌及重放均使用正式核心。
add_executable(cts_card_cost_tests CardCostTests.cpp)
add_executable(cts_advanced_attack_tests AdvancedAttackTests.cpp)
add_executable(cts_auto_play_tests AutoPlayTests.cpp)
foreach(target cts_card_cost_tests cts_advanced_attack_tests cts_auto_play_tests)
  target_link_libraries(${target} PRIVATE cts_core)
  add_test(NAME ${target} COMMAND ${target})
endforeach()

add_executable(cts_monster_card_mechanics_tests MonsterCardMechanicsTests.cpp)
target_link_libraries(cts_monster_card_mechanics_tests PRIVATE cts_core)
add_test(NAME cts_monster_card_mechanics_tests COMMAND cts_monster_card_mechanics_tests)

add_executable(cts_enemy_defeat_tests EnemyDefeatTests.cpp)
target_link_libraries(cts_enemy_defeat_tests PRIVATE cts_core cts_content)
add_test(NAME cts_enemy_defeat_tests COMMAND cts_enemy_defeat_tests)
