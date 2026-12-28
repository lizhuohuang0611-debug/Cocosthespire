/***************************************************************************
  文件名称：Monsters.h
  功    能：声明用于组织怪物定义、行动选择与战斗阵容的接口和数据类型。
  调用关系：BattleFacadeAdapter、AdventureContent、BattleContent 引用本文件的声明，
            主要使用 Encounters、ContentProvider 中的声明。
  说    明：具体实现位于 Monsters.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/Maps/Encounters.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 与组号、实体 ID 分离。同种敌人共享只读定义，按开战站位选择各自的行动序列。
/***************************************************************************
  类型名称：MonsterOpening
  功    能：保存怪物开场相关的格挡、人工制品、barricade。
  说    明：包含 block、artifact、barricade、asleep、metallicize 等字段。
 ***************************************************************************/
struct MonsterOpening {
  int block = 0;
  int artifact = 0;
  bool barricade = false;
  bool asleep = false;
  int metallicize = 0;
  int regeneration = 0;
};

// 不是玩家牌的 TargetBinding。友方支援指向开战站位，绝不能发给预告中的玩家。
/***************************************************************************
  类型名称：MonsterSupport
  功    能：为怪物支援定义类型别名。
  说    明：对应 battle::EnemySupport，用于游戏内容中的怪物支援。
 ***************************************************************************/
using MonsterSupport = battle::EnemySupport;
/***************************************************************************
  类型名称：AllyEffect
  功    能：为队友效果定义类型别名。
  说    明：对应 battle::EnemyAid，用于游戏内容中的队友效果。
 ***************************************************************************/
using AllyEffect = battle::EnemyAid;
/***************************************************************************
  类型名称：MonsterAbility
  功    能：为怪物能力定义类型别名。
  说    明：对应 battle::MonsterMechanic，用于游戏内容中的怪物能力。
 ***************************************************************************/
using MonsterAbility = battle::MonsterMechanic;
using battle::MonsterFacts;

/***************************************************************************
  类型名称：MonsterMove
  功    能：保存怪物移动相关的编号、名称、效果。
  说    明：包含 id、name、effects、allies、special 字段。
 ***************************************************************************/
struct MonsterMove {
  std::uint32_t id;
  std::string_view name;
  std::vector<battle::EffectSpec> effects;
  AllyEffect allies{};
  // 目录明确区分额外机制与可直接执行的基础效果，不能把说明文字当战斗行为。
  std::string_view special{};
};

/***************************************************************************
  类型名称：MonsterInfo
  功    能：保存怪物信息相关的错误码、名称、单人。
  说    明：继承 battle::IEnemyPolicy，实现 FindMove、Decide、plan。
 ***************************************************************************/
struct MonsterInfo final : battle::IEnemyPolicy {
  std::uint32_t code;
  std::string_view name;
  battle::EnemyDefinition solo;
  battle::EnemyDefinition duo;
  MonsterOpening opening;
  MonsterAbility ability;
  std::vector<MonsterMove> moves;  // 含开场、普通招及条件替换；位置不表示轮次。
  // 每行是一个同种实例的循环，元素为该定义的局部招式号。死亡不重排实例。
  std::vector<std::vector<unsigned>> rotations;

  /***************************************************************************
    函数名称：MonsterInfo
    功    能：初始化 MonsterInfo 对象，接收错误码、名称、生命值。
    输入参数：code：用于区分错误或状态的编号；name：标识对象的名称；hp：当前生命值；opening：开场；
              ability：能力；moves：怪物移动列表参数；rotations：数值列表列表参数；
              duoHp：双人生命值，默认为 std::nullopt。
    返 回 值：无。
    说    明：由 MonsterInfo 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  MonsterInfo(std::uint32_t code, std::string_view name, int hp,
              MonsterOpening opening, MonsterAbility ability,
              std::vector<MonsterMove> moves,
              std::vector<std::vector<unsigned>> rotations,
              std::optional<int> duoHp = std::nullopt);
  /***************************************************************************
    函数名称：FindMove
    功    能：计算怪物移动中的查找移动。
    输入参数：moveId：移动编号。
    返 回 值：怪物移动指针。
    说    明：查询 MonsterInfo 当前保存的数据。
   ***************************************************************************/
  const MonsterMove* FindMove(std::uint32_t moveId) const;
  /***************************************************************************
    函数名称：Decide
    功    能：按决策输入选择怪物招式和目标。
    输入参数：view：待补充的公开视图；random：用于候选抽取的随机源；facts：事实。
    返 回 值：敌人的行动计划及目标。
    说    明：查询 MonsterInfo 当前保存的数据。
   ***************************************************************************/
  battle::EnemyPlan Decide(const battle::EnemyDecisionView& view,
                           battle::DecisionRandom& random,
                           const MonsterFacts& facts) const;
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：view：待补充的公开视图；random：用于候选抽取的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  battle::EnemyPlan plan(const battle::EnemyDecisionView& view,
                         battle::DecisionRandom& random) const override;
};

/***************************************************************************
  类型名称：MonsterEncounter
  功    能：保存怪物遭遇相关的键、名称、阵容。
  说    明：包含 key、name、lineup、tag 字段。
 ***************************************************************************/
struct MonsterEncounter {
  EncounterGroup key;
  std::string_view name;
  std::vector<std::uint32_t> lineup;  // 从左至右，每一项创建单独的实体。
  std::string_view tag;               // 设计编号 W01～W12、S01～S12、E01～E09。
};

/***************************************************************************
  函数名称：Monsters
  功    能：读取怪物目录。
  输入参数：无。
  返 回 值：包含怪物属性和招式的目录。
  说    明：按怪物定义编号定位相应配置。
 ***************************************************************************/
const std::vector<MonsterInfo>& Monsters();
/***************************************************************************
  函数名称：FindMonster
  功    能：计算怪物信息中的查找怪物。
  输入参数：code：用于区分错误或状态的编号。
  返 回 值：怪物信息指针。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
const MonsterInfo* FindMonster(std::uint32_t code);
/***************************************************************************
  函数名称：MonsterForDefinition
  功    能：取得怪物对应定义。
  输入参数：id：待定位的敌人定义编号。
  返 回 值：怪物信息指针。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
const MonsterInfo* MonsterForDefinition(battle::EnemyDefinitionId id);
/***************************************************************************
  函数名称：MonsterEncounters
  功    能：取得怪物遭遇。
  输入参数：无。
  返 回 值：怪物遭遇列表的引用。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
const std::vector<MonsterEncounter>& MonsterEncounters();
/***************************************************************************
  函数名称：FindMonsterEncounter
  功    能：查找怪物遭遇。
  输入参数：group：当前处理的组号。
  返 回 值：怪物遭遇指针。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
const MonsterEncounter* FindMonsterEncounter(EncounterGroup group);

// ResolveEncounter 只解析普通和精英组；CurrentEnemies 还按房间解析阶段 Boss 和最终巨龙。
// 不重新抽取。非战斗、未知组或无效人数返回空。
/***************************************************************************
  类型名称：EnemyLineup
  功    能：为敌人阵容定义类型别名。
  说    明：对应 std::vector<battle::EnemyDefinitionId>，用于游戏内容中的敌人阵容。
 ***************************************************************************/
using EnemyLineup = std::vector<battle::EnemyDefinitionId>;
/***************************************************************************
  函数名称：ResolveEncounter
  功    能：计算可选敌人阵容中的结算遭遇。
  输入参数：group：当前处理的组号；playerCount：参与人数。
  返 回 值：敌人阵容，未取得结果时为空。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
std::optional<EnemyLineup> ResolveEncounter(EncounterGroup group,
                                            std::size_t playerCount);
/***************************************************************************
  函数名称：CurrentEnemies
  功    能：取得当前敌人。
  输入参数：rooms：房间进度；playerCount：参与人数。
  返 回 值：敌人阵容，未取得结果时为空。
  说    明：用于游戏内容中的组织怪物定义、行动选择与战斗阵容。
 ***************************************************************************/
std::optional<EnemyLineup> CurrentEnemies(const StageEncounters& rooms,
                                          std::size_t playerCount);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MONSTERS_H_
