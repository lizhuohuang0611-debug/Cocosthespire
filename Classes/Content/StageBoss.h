/***************************************************************************
  文件名称：StageBoss.h
  功    能：提供章节首领的行动、阵容和策略。
  调用关系：BattleFacadeAdapter、BattleContent、StageMap 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：具体实现位于 StageBoss.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// B01～B06 同时是地图候选和专属遗物池的身份。最终巨龙不在阶段池中。
/***************************************************************************
  类型名称：StageBoss
  功    能：区分章节首领的取值。
  说    明：取值包括 Taotie、Medusa、Giant、Mirror、Minotaur 等。
 ***************************************************************************/
enum class StageBoss : std::uint8_t {
  Taotie = 1,
  Medusa = 2,
  Giant = 3,
  Mirror = 4,
  Minotaur = 5,
  Angel = 6
};

/***************************************************************************
  类型名称：StageBossInfo
  功    能：保存章节首领信息相关的首领、章节、名称。
  说    明：包含 boss、stage、name、hint、solo 等字段。
 ***************************************************************************/
struct StageBossInfo {
  StageBoss boss;
  std::uint8_t stage;
  std::string_view name;
  std::string_view hint;
  battle::EnemyDefinition solo;
  battle::EnemyDefinition duo;
};

// 招式效果是基础数值。展示时可从绑定区分自身/玩家，伤害修正只由 core 执行。
/***************************************************************************
  类型名称：BossAim
  功    能：区分首领目标的取值。
  说    明：取值包括 Self、All、Single。
 ***************************************************************************/
enum class BossAim { Self, All, Single };
/***************************************************************************
  类型名称：BossMove
  功    能：保存首领移动相关的编号、名称、目标。
  说    明：包含 id、name、aim、effects 字段。
 ***************************************************************************/
struct BossMove {
  std::uint32_t id;
  std::string_view name;
  BossAim aim;
  std::vector<battle::EffectSpec> effects;
};

/***************************************************************************
  函数名称：StageBosses
  功    能：取得章节首领。
  输入参数：无。
  返 回 值：array章节首领信息6的引用。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
const std::array<StageBossInfo, 6>& StageBosses();
/***************************************************************************
  函数名称：FindBossMove
  功    能：查找首领移动。
  输入参数：moveId：移动编号。
  返 回 值：首领移动指针。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
const BossMove* FindBossMove(std::uint32_t moveId);
// 按开战人数选一次；玩家退场后不重新缩放生命。
/***************************************************************************
  函数名称：BossDefinition
  功    能：取得首领定义。
  输入参数：boss：当前首领；playerCount：参与人数。
  返 回 值：敌人属性和行动配置指针。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
const battle::EnemyDefinition* BossDefinition(StageBoss boss,
                                              std::size_t playerCount);
// 站位即结算顺序：本体在前，矿石为待召唤槽，小天使开场在场。
// 未知阶段 Boss 或不支持的人数返回空阵容。
/***************************************************************************
  函数名称：BossLineup
  功    能：取得首领阵容。
  输入参数：boss：当前首领；playerCount：参与人数。
  返 回 值：敌人定义编号列表。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
std::vector<battle::EnemyDefinitionId> BossLineup(StageBoss boss,
                                                  std::size_t playerCount);
/***************************************************************************
  函数名称：FindBossEnemy
  功    能：查找首领敌人。
  输入参数：id：待定位的敌人定义编号。
  返 回 值：敌人属性和行动配置指针。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
const battle::EnemyDefinition* FindBossEnemy(battle::EnemyDefinitionId id);
/***************************************************************************
  函数名称：BossEnemyName
  功    能：取得首领敌人名称。
  输入参数：id：待定位的敌人定义编号。
  返 回 值：首领敌人名称对应的文本。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
std::string_view BossEnemyName(battle::EnemyDefinitionId id);
/***************************************************************************
  函数名称：FindBossPolicy
  功    能：查找首领策略。
  输入参数：id：待定位的敌人策略编号。
  返 回 值：I敌人策略指针。
  说    明：用于游戏内容中的提供章节首领的行动、阵容和策略。
 ***************************************************************************/
const battle::IEnemyPolicy* FindBossPolicy(battle::EnemyPolicyId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_STAGEBOSS_H_
