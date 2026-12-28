# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：组织内容库与内容测试目标。
# 调用关系：上层构建引入 cts_content，内容库链接 cts_core。
# 说    明：卡牌、冒险与事件等内容实现通过同一静态库提供。
# ***************************************************************************
add_library(cts_content STATIC
  RunStatistics.cpp
  CardCatalog.h CardCatalog.cpp CardRewards.h CardRewards.cpp
  CardDescriptions.h CardDescriptions.cpp
  Maps/StageMap.h Maps/StageMap.cpp Maps/Encounters.h Maps/Encounters.cpp
  Events/EventCatalog.h Events/EventCatalog.cpp
  Events/EventRun.h Events/EventRun.cpp Events/EventEffects.cpp
  BattleContent.h BattleContent.cpp Characters.h
  AdventureResources.h AdventureResources.cpp
  AdventureSave.h AdventureSave.cpp
  Dragon.h Dragon.cpp Shop.h Shop.cpp
  Events/EventBenefits.h Events/EventBenefits.cpp
  EnemyEffects.h StageBoss.h StageBoss.cpp
  Monsters.h Monsters.cpp MonsterCatalog.cpp
  Relics/RelicCatalog.h Relics/RelicCatalog.cpp
  Relics/RelicRegistry.h Relics/RelicRegistry.cpp
  Potions/PotionCatalog.h Potions/PotionCatalog.cpp
  Relics/BattleRelics.h Relics/BattleRelics.cpp
  Relics/RelicPool.h Relics/RelicPool.cpp
  Relics/AncientRelics.h Relics/AncientRelics.cpp
  Relics/BossRewards.h Relics/BossRewards.cpp
  Cards/Definitions.h Cards/Rules.cpp
  Cards/AdvancedCards.h Cards/AdvancedCards.cpp Cards/AdvancedHeroes.cpp
  Cards/AutoCards.cpp Cards/DefenseCards.cpp Cards/PileCards.cpp
  Cards/ScalingCards.cpp Cards/ReactionCards.cpp
  Cards/Ironclad.cpp Cards/Silent.cpp Cards/Ronin.cpp
  Cards/Colorless.cpp Cards/Special.cpp
)
target_link_libraries(cts_content PUBLIC cts_core)
set_target_properties(cts_content PROPERTIES CXX_EXTENSIONS OFF)

# 沿用原有冒险入口宏；当前正式卡牌和巨龙依赖 P6 G1～G4，不能回退到旧核心。
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Contracts/GameState.h" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Contracts/BattleSystem.h")
  set(CTS_CONTENT_HAS_P5B ON)
  target_compile_definitions(cts_content PUBLIC CTS_CONTENT_HAS_P5B=1)
  target_sources(cts_content PRIVATE AdventureContent.h AdventureContent.cpp AdventureRun.h AdventureRun.cpp
    AdventureRewards.cpp AdventureBattleClient.h AdventureBattleClient.cpp)
endif()

if(BUILD_TESTING)
  function(cts_content_test target source)
    add_executable(${target} Tests/${source})
    target_link_libraries(${target} PRIVATE cts_content)
    add_test(NAME ${target} COMMAND ${target})
  endfunction()

  cts_content_test(cts_card_tests CardTests.cpp)
  cts_content_test(cts_starter_expansion_tests StarterExpansionTests.cpp)
  cts_content_test(cts_advanced_hero_tests AdvancedHeroTests.cpp)
  cts_content_test(cts_advanced_cards_tests AdvancedCardsTests.cpp)
  cts_content_test(cts_auto_cards_tests AutoCardsTests.cpp)
  cts_content_test(cts_defense_cards_tests DefenseCardsTests.cpp)
  cts_content_test(cts_pile_cards_tests PileCardsTests.cpp)
  cts_content_test(cts_scaling_cards_tests ScalingCardsTests.cpp)
  cts_content_test(cts_reaction_cards_tests ReactionCardsTests.cpp)
  cts_content_test(cts_gaze_tests GazeTests.cpp)
  cts_content_test(cts_card_description_tests CardDescriptionTests.cpp)
  target_compile_definitions(cts_card_description_tests PRIVATE
    CTS_CARD_TSV="${CMAKE_CURRENT_SOURCE_DIR}/../../docs/development/content-card-descriptions-c.tsv")
  cts_content_test(cts_card_reward_tests CardRewardTests.cpp)
  cts_content_test(cts_stage_boss_tests StageBossTests.cpp)
  cts_content_test(cts_monster_tests MonsterTests.cpp)
  cts_content_test(cts_monster_roster_tests MonsterRosterTests.cpp)
  cts_content_test(cts_ancient_tests AncientTests.cpp)
  cts_content_test(cts_relic_pool_tests RelicPoolTests.cpp)
  cts_content_test(cts_potion_tests PotionTests.cpp)
  cts_content_test(cts_boss_reward_tests BossRewardTests.cpp)
  cts_content_test(cts_map_tests MapTests.cpp)
  cts_content_test(cts_event_catalog_tests EventCatalogTests.cpp)
  cts_content_test(cts_event_tests EventTests.cpp)
  cts_content_test(cts_resource_tests ResourceTests.cpp)
  cts_content_test(cts_shop_tests ShopTests.cpp)
  cts_content_test(cts_ancient_playable_tests AncientPlayableTests.cpp)
  if(CTS_CONTENT_HAS_P5B)
    cts_content_test(cts_card_carry_tests CardCarryTests.cpp)
    cts_content_test(cts_battle_relic_tests BattleRelicTests.cpp)
    cts_content_test(cts_event_benefit_tests EventBenefitTests.cpp)
    cts_content_test(cts_event_relic_tests EventRelicTests.cpp)
    cts_content_test(cts_dragon_tests DragonTests.cpp)
    cts_content_test(cts_campaign_tests CampaignTests.cpp)
    cts_content_test(cts_full_run_tests FullRunTests.cpp)
    cts_content_test(cts_adventure_run_tests AdventureRunTests.cpp)
    cts_content_test(cts_enemy_gold_tests EnemyGoldTests.cpp)
    cts_content_test(cts_adventure_content_tests AdventureContentTests.cpp)
    cts_content_test(cts_adventure_save_tests AdventureSaveTests.cpp)
    cts_content_test(cts_run_statistics_tests RunStatisticsTests.cpp)
    cts_content_test(cts_run_statistics_codec_tests RunStatisticsCodecTests.cpp)
    cts_content_test(cts_potion_battle_tests PotionBattleTests.cpp)
    cts_content_test(cts_missing_colorless_tests MissingColorlessTests.cpp)
    target_link_libraries(cts_missing_colorless_tests PRIVATE cts_network)
    cts_content_test(cts_silent_ironclad_cards_tests SilentIroncladCardsTests.cpp)
    cts_content_test(cts_ronin_card_runtime_tests RoninCardRuntimeTests.cpp)
    target_link_libraries(cts_ronin_card_runtime_tests PRIVATE cts_network cts_protocol)
  endif()
endif()
