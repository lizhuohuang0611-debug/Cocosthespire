/***************************************************************************
  文件名称：Dragon.cpp
  功    能：定义最终巨龙的行动及决策策略。
  调用关系：EnemyPlanning、BattleFacadeAdapter、AdventureContent 引用本文件的实现，
            主要使用 CardCatalog、EnemyEffects 中的声明。
  说    明：对应 Dragon.h 的接口，文件内辅助逻辑服务于定义最终巨龙的行动及决策策略。
 ***************************************************************************/
#include "Content/Dragon.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using namespace enemy;
/***************************************************************************
  类型名称：Move
  功    能：为移动定义类型别名。
  说    明：对应 DragonMove，用于游戏内容中的移动。
 ***************************************************************************/
using Move = DragonMove;

constexpr EnemyPolicyId kPolicy{901};
constexpr int kPhaseHp = 333;  // 单人和双人的两条生命均使用固定值。
const EnemyDefinition kSolo{
    EnemyDefinitionId{901}, kPhaseHp, kPolicy, kPhaseHp,
    BossMechanic::Dragon,   0,        3,       {{kDormantStatus, 1}}};
const EnemyDefinition kDuo{
    EnemyDefinitionId{902}, kPhaseHp, kPolicy, kPhaseHp,
    BossMechanic::Dragon,   0,        3,       {{kDormantStatus, 1}}};
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMolten = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);

/***************************************************************************
  函数名称：GiveCard
  功    能：取得施加牌。
  输入参数：card：卡牌定义编号；count：本次处理的数量；zone：指定的牌区。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
PrimitiveEffectSpec GiveCard(CardDefinitionId card, int count, CardZone zone) {
  return {TargetBinding::IntentTargets,
          EnemyOperationSpec{EnemyOperation::GiveCards, count, card, {}, zone}};
}

/***************************************************************************
  函数名称：MeltCoins
  功    能：取得融化金币。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
PrimitiveEffectSpec MeltCoins() {
  return {
      TargetBinding::IntentTargets,
      EnemyOperationSpec{EnemyOperation::TransformCards, 0, kCoin, kMolten}};
}

/***************************************************************************
  函数名称：SelectMove
  功    能：计算移动中的选择移动。
  输入参数：view：待补充的公开视图；self：自身。
  返 回 值：移动。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
Move SelectMove(const EnemyDecisionView& view, const CombatantView& self) {
  // 出牌后或行动前毒伤都可能换阶段。只有实际行动会由核心消费开场标志。
  if (view.phase == 2 && view.phaseOpeningPending) return Move::W1;
  const auto previous =
      view.previous ? static_cast<Move>(view.previous->moveId) : Move::G1;
  if (view.reason != DecisionReason::RoundPlanning && view.previous)
    return previous;

  if (view.phase == 2) {
    switch (static_cast<Move>(view.lastExecutedMove)) {
      case Move::W2:
        return Move::W3;
      case Move::W3:
        return Move::W4;
      case Move::W4:
        return Move::W5;
      default:
        return Move::W2;
    }
  }
  // G1 只可能出现在前四轮。仅在轮初检查是否掉血，完全格挡不打断重复。
  if (previous == Move::G1 && view.round <= 4 && self.hp == self.maxHp)
    return Move::G1;
  if (previous == Move::G2) return Move::G3;
  if (previous == Move::G3) return Move::G4;
  return Move::G2;
}

/***************************************************************************
  函数名称：AffectAll
  功    能：取得影响全部。
  输入参数：id：待定位的32 位无符号整数；view：待补充的公开视图；effects：按声明顺序排列的效果。
  返 回 值：敌人的行动计划及目标。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
EnemyPlan AffectAll(std::uint32_t id, const EnemyDecisionView& view,
                    std::vector<EffectSpec> effects) {
  EnemyPlan plan{id, EnemyTargetPolicy::Specified, {}, std::move(effects)};
  for (const auto& player : view.players) {
    if (player.hp > 0) plan.preferredTargets.push_back(player.id);
  }
  return plan;
}

/***************************************************************************
  类型名称：DragonPolicy
  功    能：组织巨龙策略的计划。
  说    明：继承 IEnemyPolicy，实现 plan。
 ***************************************************************************/
class DragonPolicy final : public IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：view：待补充的公开视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom&) const override {
    const auto self = std::find_if(
        view.enemies.begin(), view.enemies.end(),
        [&](const auto& e) { return e.id == view.actor && e.hp > 0; });
    if (!view.round || self == view.enemies.end() ||
        (view.phase != 1 && view.phase != 2))
      return {};
    const auto move = SelectMove(view, *self);
    const auto id = static_cast<std::uint32_t>(move);
    switch (move) {
      case Move::G1:
        return AffectAll(id, view,
                         {Guard(30), GiveCard(kCoin, 3, CardZone::Discard)});
      case Move::G2:
        return AffectAll(id, view, {Strike(15), Apply(kFrailStatus, 1)});
      case Move::G3:
        return AffectAll(id, view,
                         {Strike(8), Strike(8), Strike(8),
                          GiveCard(kCoin, 2, CardZone::Discard)});
      case Move::G4:
        return {id, EnemyTargetPolicy::Fixed, {}, {Guard(20), Strength(4)}};
      case Move::W1:
        return AffectAll(id, view,
                         {MeltCoins(), Apply(kWeakStatus, 99),
                          Apply(kVulnerableStatus, 99)});
      case Move::W2:
        return AffectAll(id, view,
                         {Strike(15), GiveCard(kBurn, 1, CardZone::Hand)});
      case Move::W3:
      case Move::W5:
        return {id, EnemyTargetPolicy::Fixed, {}, {Guard(30), Strength(3)}};
      case Move::W4:
        return AffectAll(
            id, view,
            {Strike(8), Strike(8), GiveCard(kBurn, 2, CardZone::Hand)});
    }
    return {};
  }
};
}  // namespace

/***************************************************************************
  函数名称：DragonDefinition
  功    能：取得巨龙定义。
  输入参数：playerCount：参与人数。
  返 回 值：敌人属性和行动配置指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const battle::EnemyDefinition* DragonDefinition(std::size_t playerCount) {
  if (playerCount == 1) return &kSolo;
  if (playerCount == 2) return &kDuo;
  return nullptr;
}

/***************************************************************************
  函数名称：FindDragonPolicy
  功    能：查找巨龙策略。
  输入参数：id：待定位的敌人策略编号。
  返 回 值：I敌人策略指针。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
const battle::IEnemyPolicy* FindDragonPolicy(battle::EnemyPolicyId id) {
  static const DragonPolicy policy;
  return id == kPolicy ? &policy : nullptr;
}

}  // namespace cts::content
