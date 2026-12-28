# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：将战斗规则、模型和执行器组织为 cts_core。
# 调用关系：由平台构建入口引入，内容和网络库链接该目标。
# 说    明：静态库提供核心契约和结算逻辑，场景代码在游戏目标中编译。
# ***************************************************************************
# 构建独立于游戏引擎的核心静态库，显式列出 A 成员负责的源文件。
add_library(cts_core STATIC
  CoreSmoke.cpp
  CoreSmoke.h
  ../Common/Ids.h
  Contracts/BattleTypes.h
  ../Model/PlayerState.h
  ../Model/EnemyState.h
  ../Model/BattleState.h
  ../Model/BattleState.cpp
)

# P0.3 行为执行框架。
target_sources(cts_core PRIVATE
  ../Battle/Actions/ActionTypes.h
  ../Battle/Actions/GameAction.h
  ../Battle/Actions/ActionContext.h
  ../Battle/Actions/ActionContext.cpp
  ../Battle/Actions/ActionQueue.h
  ../Battle/Actions/ActionQueue.cpp
  ../Battle/Actions/ActionExecutor.h
  ../Battle/Actions/ActionExecutor.cpp
)

# P0.4：将伤害行为和伤害规则编译进 Core 静态库。
target_sources(cts_core PRIVATE
  ../Battle/Actions/DamageAction.h
  ../Battle/Actions/DamageAction.cpp
  ../Battle/Systems/DamageResolver.h
  ../Battle/Systems/DamageResolver.cpp
)

# P1：卡牌基础模型、牌区管理与效果解析。
target_sources(cts_core PRIVATE
  Contracts/ContentTypes.h
  ../Model/CardInstance.h
  ../Model/CardPiles.h
  ../Battle/Systems/CardPileSystem.h
  ../Battle/Systems/CardPileSystem.cpp
  ../Battle/Systems/EffectResolver.h
  ../Battle/Systems/EffectResolver.cpp
)

# P1.6—P1.8：死亡与终局控制、出牌规则及出牌行为。
target_sources(cts_core PRIVATE
  ../Battle/Systems/BattleLifecycle.h
  ../Battle/Systems/BattleLifecycle.cpp
  ../Battle/Systems/PlayCardSystem.h
  ../Battle/Systems/PlayCardSystem.cpp
  ../Battle/Systems/PotionSystem.h
  ../Battle/Systems/PotionSystem.cpp
  ../Battle/Systems/PotionEffectsRuntime.cpp
  ../Battle/Actions/PlayCardAction.h
  ../Battle/Actions/PlayCardAction.cpp
)

# P2：普通抽牌规则、抽牌行为、洗牌行为。
target_sources(cts_core PRIVATE
  ../Battle/Systems/DrawSystem.h
  ../Battle/Systems/DrawSystem.cpp
  ../Battle/Actions/DrawCardsAction.h
  ../Battle/Actions/DrawCardsAction.cpp
  ../Battle/Actions/ReshuffleAction.h
  ../Battle/Actions/ReshuffleAction.cpp
)

# 将 Classes/ 设为链接 cts_core 的目标所使用的头文件搜索根目录。
target_include_directories(cts_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

# 要求至少支持 C++17，并关闭编译器特有的语言扩展。
target_compile_features(cts_core PUBLIC cxx_std_17)
set_target_properties(cts_core PROPERTIES CXX_EXTENSIONS OFF)

# MSVC 统一使用 UTF-8 处理源文件和字符串。
if(MSVC)
  target_compile_options(cts_core PUBLIC /utf-8)
endif()

# CTS_P3_CORE：P3 回合与格挡模块。
target_sources(cts_core PRIVATE
  ../Battle/Actions/GainBlockAction.h
  ../Battle/Actions/GainBlockAction.cpp
  ../Battle/Systems/TurnManager.h
  ../Battle/Systems/TurnManager.cpp
)

# CTS_P4_CORE：P4 状态与触发。
target_sources(cts_core PRIVATE
  Contracts/StatusIds.h
  ../Model/StatusEffect.h
  ../Battle/Systems/StatusSystem.h
  ../Battle/Systems/StatusSystem.cpp
  ../Battle/Actions/StatusActions.h
  ../Battle/Actions/StatusActions.cpp
  ../Battle/Systems/HookSystem.h
  ../Battle/Systems/HookSystem.cpp
)

# CTS_P48_CORE：P4.8 内容装配与敌人计划。
target_sources(cts_core PRIVATE
  Contracts/ContentProvider.h
  ../Battle/Systems/ContentAssembly.h
  ../Battle/Systems/ContentAssembly.cpp
  ../Battle/Systems/EnemyPlanning.h
  ../Battle/Systems/EnemyPlanning.cpp
  ../Battle/Systems/EnemyReactions.cpp
  ../Battle/Systems/EnemyDefeat.cpp
  ../Battle/Systems/EnemyGold.cpp
  ../Battle/Systems/EnemyCards.cpp
  ../Battle/Systems/EventRelicRuntime.cpp
  ../Battle/Systems/BossMechanics.h
  ../Battle/Systems/BossMechanics.cpp
)

# CTS_P48B_CORE：运行时内容规则。
target_sources(cts_core PRIVATE
  ../Battle/Systems/RuntimeEffectSystem.h
  ../Battle/Systems/RuntimeEffectSystem.cpp
)

# CTS_P48C1_CORE：选择请求规则与测试。
target_sources(cts_core PRIVATE
  ../Battle/Systems/ChoiceSystem.h
  ../Battle/Systems/ChoiceSystem.cpp
)

# P4.8C2：选牌等待及移动行为。
target_sources(cts_core PRIVATE
  ../Battle/Actions/ChoiceActions.h
  ../Battle/Actions/ChoiceActions.cpp
)

# P5A：公开战斗协议及房主入口。
target_sources(cts_core PRIVATE
  Contracts/BattleProtocol.h
  Contracts/BattleSystem.h
  ../Battle/Systems/BattleSystem.cpp
)

# P5B：真实事件收集和本地客户端。
target_sources(cts_core PRIVATE
  ../Battle/Systems/BattleEventDispatcher.h
  ../Battle/Systems/BattleEventDispatcher.cpp
  Contracts/LocalBattleClient.h
  ../Battle/Systems/LocalBattleClient.cpp
  Contracts/GameState.h
  ../Model/GameState.cpp
)

# P6：基础资源、状态移除与常规抽牌修正。
target_sources(cts_core PRIVATE
  ../Battle/Actions/ResourceActions.h
  ../Battle/Actions/ResourceActions.cpp
  ../Battle/Actions/GroupEffectAction.h
  ../Battle/Actions/GroupEffectAction.cpp
)

# P8.2 G：战斗内造牌、复制与变化。
target_sources(cts_core PRIVATE
  ../Battle/Systems/CardMutationSystem.h
  ../Battle/Systems/CardMutationSystem.cpp
  ../Battle/Systems/CardCostSystem.h ../Battle/Systems/CardCostSystem.cpp
  ../Battle/Systems/CardTriggers.h ../Battle/Systems/CardTriggers.cpp
  ../Battle/Systems/HeroAttackRuntime.h ../Battle/Systems/HeroAttackRuntime.cpp
  ../Battle/Systems/RoninCardRuntime.h ../Battle/Systems/RoninCardRuntime.cpp
  ../Battle/Systems/MissingColorless.h ../Battle/Systems/MissingColorless.cpp
  ../Battle/Systems/AdvancedAttack.h ../Battle/Systems/AdvancedAttack.cpp
  ../Battle/Systems/AutoPlaySystem.h ../Battle/Systems/AutoPlaySystem.cpp
  ../Battle/Systems/PileOperations.h ../Battle/Systems/PileOperations.cpp
)
