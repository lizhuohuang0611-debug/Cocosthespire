add_library(cts_content STATIC
    CardCatalog.h CardCatalog.cpp CardRewards.h CardRewards.cpp
    Maps/StageMap.h Maps/StageMap.cpp Maps/Encounters.h Maps/Encounters.cpp
    Events/EventCatalog.h Events/EventCatalog.cpp
    Events/EventRun.h Events/EventRun.cpp Events/EventEffects.cpp
    BattleContent.h BattleContent.cpp Characters.h
    AdventureResources.h AdventureResources.cpp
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
    Cards/Ironclad.cpp Cards/Silent.cpp Cards/Ronin.cpp
    Cards/Colorless.cpp Cards/Special.cpp
)
target_link_libraries(cts_content PUBLIC cts_core)
set_target_properties(cts_content PROPERTIES CXX_EXTENSIONS OFF)

# 老核心也声明了选牌规格，但尚不能恢复执行。P5B 才提供完整的冒险入口。
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Contracts/GameState.h" AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Contracts/BattleSystem.h")
    set(CTS_CONTENT_HAS_P5B ON)
    target_compile_definitions(cts_content PUBLIC CTS_CONTENT_HAS_P5B=1)
    target_sources(cts_content PRIVATE AdventureContent.h AdventureContent.cpp AdventureRun.h AdventureRun.cpp
        AdventureBattleClient.h AdventureBattleClient.cpp)
endif()

if(BUILD_TESTING)
    function(cts_content_test target source)
        add_executable(${target} Tests/${source})
        target_link_libraries(${target} PRIVATE cts_content)
        add_test(NAME ${target} COMMAND ${target})
    endfunction()

    cts_content_test(cts_card_tests CardTests.cpp)
    cts_content_test(cts_card_reward_tests CardRewardTests.cpp)
    cts_content_test(cts_stage_boss_tests StageBossTests.cpp)
    cts_content_test(cts_monster_tests MonsterTests.cpp)
    cts_content_test(cts_ancient_tests AncientTests.cpp)
    cts_content_test(cts_relic_pool_tests RelicPoolTests.cpp)
    cts_content_test(cts_potion_tests PotionTests.cpp)
    cts_content_test(cts_boss_reward_tests BossRewardTests.cpp)
    cts_content_test(cts_map_tests MapTests.cpp)
    cts_content_test(cts_event_catalog_tests EventCatalogTests.cpp)
    cts_content_test(cts_event_tests EventTests.cpp)
    cts_content_test(cts_resource_tests ResourceTests.cpp)
    if(CTS_CONTENT_HAS_P5B)
        cts_content_test(cts_battle_relic_tests BattleRelicTests.cpp)
        cts_content_test(cts_adventure_run_tests AdventureRunTests.cpp)
        cts_content_test(cts_adventure_content_tests AdventureContentTests.cpp)
    endif()
endif()
