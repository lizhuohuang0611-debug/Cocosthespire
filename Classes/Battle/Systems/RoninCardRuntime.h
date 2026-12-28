/***************************************************************************
  文件名称：RoninCardRuntime.h
  功    能：声明用于处理浪人的延迟伤害、专注损失及回合触发的接口和数据类型。
  调用关系：DamageResolver、RoninCardRuntimeTests、PlayerState 引用本文件的声明，
            主要使用 ContentTypes 中的声明。
  说    明：具体实现位于 RoninCardRuntime.cpp，调用方通过本文件使用战斗规则接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_

#include <memory>
#include <vector>

#include "Core/Contracts/ContentTypes.h"

namespace cts::battle {
class ContentRegistry;
class GameAction;
struct BattleState;
struct DamageRequest;
struct PlayerState;

// 在敌人原始攻击时记录。只有 Reduce 使用层数。
/***************************************************************************
  类型名称：EnemyAttackFocusLoss
  功    能：保存敌人攻击专注损失相关的模式、层数。
  说    明：包含 mode、stacks 字段。
 ***************************************************************************/
struct EnemyAttackFocusLoss {
  /***************************************************************************
    类型名称：Mode
    功    能：区分模式的取值。
    说    明：取值包括 Protected、Reduce、Clear。
   ***************************************************************************/
  enum class Mode { Protected, Reduce, Clear };
  Mode mode = Mode::Clear;
  unsigned stacks = 0;
};

namespace RoninCardRuntime {

/***************************************************************************
  类型名称：DeferredHit
  功    能：保存延迟命中相关的来源、数值、命中轮次。
  说    明：包含 source、amount、hitRound、focusLoss 字段。
 ***************************************************************************/
struct DeferredHit {
  EntityId source{};
  int amount = 0;
  std::uint32_t hitRound = 0;
  EnemyAttackFocusLoss focusLoss;
};

/***************************************************************************
  类型名称：State
  功    能：保存状态相关的佯攻、流程损失、延迟敌人攻击。
  说    明：包含 feints、flowLoss、delayEnemyAttacks、deferredHits 字段。
 ***************************************************************************/
struct State {
  std::vector<CardGenerationEntry> feints;
  unsigned flowLoss = 0;
  bool delayEnemyAttacks = false;
  std::vector<DeferredHit> deferredHits;
};

/***************************************************************************
  函数名称：ValidTrigger
  功    能：检查触发器是否合法。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
bool ValidTrigger(const CardTriggerSpec& spec, const ContentRegistry& registry);
/***************************************************************************
  函数名称：Install
  功    能：安装。
  输入参数：player：玩家状态，通过引用传入；spec：待解释的效果规格。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
bool Install(PlayerState& player, const CardTriggerSpec& spec);

// 格挡和原始伤害限制生效后、按当前生命截断前传入正值余量。推迟到目标下回合结束时返回真。
/***************************************************************************
  函数名称：DeferEnemyAttack
  功    能：延迟敌人攻击。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；request：本次请求；amount：本次数值变化量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount);

// 在敌方攻击实际扣血和复活后调用，返回假表示状态更新无效。
/***************************************************************************
  函数名称：ApplyEnemyAttackFocusLoss
  功    能：应用敌人攻击专注损失。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；request：本次请求。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request);

/***************************************************************************
  函数名称：BeforeTurnCleanup
  功    能：取得之前回合清理。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player);
/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：取得之后常规抽牌。
  输入参数：player：玩家身份；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：用于战斗规则中的处理浪人的延迟伤害、专注损失及回合触发。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry);

}  // namespace RoninCardRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
