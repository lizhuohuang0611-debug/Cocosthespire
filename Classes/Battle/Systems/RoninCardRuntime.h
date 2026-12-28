/***************************************************************************
  文件名称：RoninCardRuntime.h
  功    能：处理浪人的延迟伤害、专注损失及回合触发。
  调用关系：DamageResolver、RoninCardRuntimeTests、PlayerState 引用本文件的声明，
            主要使用 ContentTypes 中的声明。
  说    明：延迟攻击保存原命中时的专注规则，轮末只结算已到期的记录。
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

/***************************************************************************
  类型名称：EnemyAttackFocusLoss
  功    能：记录敌方命中时的专注扣减规则。
  说    明：受保护时保留专注，减层模式记录扣减数量，清空模式移除全部层数。
 ***************************************************************************/
struct EnemyAttackFocusLoss {
  /***************************************************************************
    类型名称：Mode
    功    能：指定命中后的专注处理方式。
    说    明：保护、减层或清空三种模式互斥。
   ***************************************************************************/
  enum class Mode { Protected, Reduce, Clear };
  Mode mode = Mode::Clear;
  unsigned stacks = 0;
};

namespace RoninCardRuntime {

/***************************************************************************
  类型名称：DeferredHit
  功    能：保存待结算的敌方命中。
  说    明：保留原命中轮次和专注扣减方式，避免延迟结算时重新取值。
 ***************************************************************************/
struct DeferredHit {
  EntityId source{};
  int amount = 0;
  std::uint32_t hitRound = 0;
  EnemyAttackFocusLoss focusLoss;
};

/***************************************************************************
  类型名称：State
  功    能：保存单个席位的浪人机制进度。
  说    明：持续规则与待处理命中分开记录，按轮次消费延迟伤害。
 ***************************************************************************/
struct State {
  std::vector<CardGenerationEntry> feints;
  unsigned flowLoss = 0;
  bool delayEnemyAttacks = false;
  // 轮末只结算早于当前轮的命中，新记录保留到下一轮。
  std::vector<DeferredHit> deferredHits;
};

/***************************************************************************
  函数名称：ValidTrigger
  功    能：校验浪人卡牌触发规则。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：仅接受即时响应，按佯攻、流转和延迟伤害分别核对参数。
 ***************************************************************************/
bool ValidTrigger(const CardTriggerSpec& spec, const ContentRegistry& registry);
/***************************************************************************
  函数名称：Install
  功    能：登记浪人的持续规则。
  输入参数：player：玩家状态，通过引用传入；spec：待解释的效果规格。
  返 回 值：成功登记支持的响应时为 true，响应或参数无效时为 false。
  说    明：按响应保存变牌定义、专注减层量或延迟攻击开关。
 ***************************************************************************/
bool Install(PlayerState& player, const CardTriggerSpec& spec);

// 格挡和原始伤害限制生效后、按当前生命截断前传入正值余量。推迟到目标下回合结束时返回真。
/***************************************************************************
  函数名称：DeferEnemyAttack
  功    能：记录需要延迟结算的敌方攻击。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；request：本次请求；amount：本次数值变化量。
  返 回 值：成功登记延迟命中时为 true，否则为 false。
  说    明：只延迟符合条件的正值攻击，已携带延迟记录的伤害不再延期。
 ***************************************************************************/
bool DeferEnemyAttack(const BattleState& state, PlayerState& player,
                      const DamageRequest& request, int amount);

// 在敌方攻击实际扣血和复活后调用，返回假表示状态更新无效。
/***************************************************************************
  函数名称：ApplyEnemyAttackFocusLoss
  功    能：结算敌方攻击造成的专注损失。
  输入参数：state：战斗状态，通过引用传入；player：玩家状态，通过引用传入；request：本次请求。
  返 回 值：无需扣减或扣减成功时为 true，状态处理故障时为 false。
  说    明：延迟命中沿用原记录，普通命中按当前状态判定保护、减层或清空。
 ***************************************************************************/
bool ApplyEnemyAttackFocusLoss(BattleState& state, PlayerState& player,
                               const DamageRequest& request);

/***************************************************************************
  函数名称：BeforeTurnCleanup
  功    能：构造轮末清理前的延迟伤害行为。
  输入参数：player：玩家身份。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：仅处理早于当前轮的命中，保留本轮新记录。
 ***************************************************************************/
std::unique_ptr<GameAction> BeforeTurnCleanup(PlayerId player);
/***************************************************************************
  函数名称：AfterNormalDraw
  功    能：构造常规抽牌后的佯攻行为。
  输入参数：player：玩家身份；registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方独占的战斗行为对象。
  说    明：根据该席位保存的佯攻记录安排选牌和变牌。
 ***************************************************************************/
std::unique_ptr<GameAction> AfterNormalDraw(PlayerId player,
                                            const ContentRegistry* registry);

}  // namespace RoninCardRuntime
}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RONIN_CARD_RUNTIME_H_
