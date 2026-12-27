/***************************************************************************
  文件名称：P7SelectionTests.cpp
  功    能：验证实际选牌结果、空结果和离手前下标。
  调用关系：独立 CTest；使用真实 BattleSystem、真实挂起与恢复。
  说    明：测试专用规则只读，不参与正式卡库或修改 Core 状态。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "EventTestRegistry.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
constexpr b::ContentRuleId kProbeRule{900};
constexpr b::CardDefinitionId kChoose{901};
constexpr b::CardDefinitionId kInspect{902};
constexpr b::CardDefinitionId kEmpty{903};

/***************************************************************************
  函数名称：Require
  功    能：断言测试条件。
  输入参数：ok、message。
  返 回 值：无。
  说    明：Release 下也有效。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：ProbeRule
  功    能：通过格挡数值观测本次真实选择和手牌原下标。
  说    明：参数 0 检查选择顺序；1 检查选零张；2 检查新链无旧结果；
            3 检查无候选；每次执行都验证原下标。
 ***************************************************************************/
class ProbeRule final : public b::IContentRule {
 public:
  std::size_t expected_index = 0;  // 仅测试夹具配置，正式规则不得保存权威状态。

  /***************************************************************************
    函数名称：evaluate
    功    能：检查实际运行时只读数据，成功时给 1 格挡。
    输入参数：view、args。
    返 回 值：基础效果序列。
    说    明：失败抛出，由真实 Core 转为故障，测试据此失败。
   ***************************************************************************/
  std::vector<b::PrimitiveEffectSpec> evaluate(
      const b::EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    Require(view.resolvingCard.has_value(), "resolving card missing");
    Require(view.resolvingHandIndex == expected_index, "original hand index");
    const auto mode = args.at(0);
    if (mode == 2) {
      Require(!view.lastSelection, "previous root must not leak selection");
    } else {
      Require(view.lastSelection.has_value(), "selection result missing");
      const auto& result = *view.lastSelection;
      Require(result.source == b::CardZone::Hand, "selection source");
      Require(result.destination ==
                  (mode == 0 ? b::CardZone::Discard : b::CardZone::Exhaust),
              "selection destination");
      if (mode == 0) {
        Require(result.cards.size() == 2 &&
                    result.cards[0].id == b::CardInstanceId{3} &&
                    result.cards[0].definition == f::kDraw &&
                    result.cards[1].id == b::CardInstanceId{2} &&
                    result.cards[1].definition == f::kStrike &&
                    result.cards[1].upgraded,
                "actual selected instances, forms and submitted order");
      } else {
        Require(result.cards.empty(),
                "empty selection must replace prior group");
      }
    }
    return {{b::TargetBinding::Actor, b::GainBlockSpec{1}}};
  }
};

/***************************************************************************
  类型名称：Registry
  功    能：在已有事件夹具上加入三张测试牌与只读探针。
  说    明：不继承 final 夹具，使用组合；正式定义仍由 B 维护。
 ***************************************************************************/
class Registry final : public b::ContentRegistry {
 public:
  f::Registry base;
  ProbeRule rule;

  /***************************************************************************
    函数名称：Registry
    功    能：构造选择、空候选和独立位置探针牌。
    输入参数：无。
    返 回 值：无。
    说    明：选择以紧邻的 Request/Move 对表达。
   ***************************************************************************/
  Registry() {
    const auto choose = [](std::uint8_t min, std::uint8_t max) {
      return b::PrimitiveEffectSpec{
          b::TargetBinding::Actor,
          b::RequestChoiceSpec{{b::TargetDomain::OwnHand, min, max}}};
    };
    const auto move = [](b::CardZone zone) {
      return b::PrimitiveEffectSpec{b::TargetBinding::ChoiceTargets,
                                    b::MoveChosenCardsSpec{zone}};
    };
    b::CardDefinition card{};
    card.id = kChoose;
    card.base.effects = {choose(2, 2),
                         move(b::CardZone::Discard),
                         b::CustomEffectSpec{kProbeRule, {0}},
                         choose(0, 1),
                         move(b::CardZone::Exhaust),
                         b::CustomEffectSpec{kProbeRule, {1}}};
    base.cards.push_back(card);
    card.id = kInspect;
    card.base.effects = {b::CustomEffectSpec{kProbeRule, {2}}};
    base.cards.push_back(card);
    card.id = kEmpty;
    card.base.effects = {choose(1, 1), move(b::CardZone::Exhaust),
                         b::CustomEffectSpec{kProbeRule, {3}}};
    base.cards.push_back(card);
  }
  // 测试注册表的值查询全部委托已有夹具，只有本测试规则独立提供。
  const b::CardDefinition* findCard(b::CardDefinitionId id) const override {
    return base.findCard(id);
  }
  const b::CharacterDefinition* findCharacter(
      b::CharacterDefinitionId id) const override {
    return base.findCharacter(id);
  }
  const b::RelicDefinition* findRelic(b::RelicDefinitionId id) const override {
    return base.findRelic(id);
  }
  const b::EnemyDefinition* findEnemy(b::EnemyDefinitionId id) const override {
    return base.findEnemy(id);
  }
  const b::IEnemyPolicy* findEnemyPolicy(b::EnemyPolicyId id) const override {
    return base.findEnemyPolicy(id);
  }
  const b::IContentRule* findRule(b::ContentRuleId id) const override {
    return id == kProbeRule ? &rule : nullptr;
  }
};

/***************************************************************************
  函数名称：Submit / Play
  功    能：通过真实公共命令入口推进战斗并检查错误。
  输入参数：core、sequence、command 或手牌 ID。
  返 回 值：权威更新。
  说    明：不写入内部状态，序号和 ID 对应。
 ***************************************************************************/
b::BattleUpdate Submit(b::BattleSystem& core, std::uint64_t sequence,
                       b::BattleCommand command) {
  const auto snap = core.snapshot();
  return core.submit(f::kA, {snap.stamp, f::kA, b::CommandId{sequence},
                             sequence, std::move(command)});
}
b::BattleUpdate Play(b::BattleSystem& core, Registry& registry,
                     std::uint64_t sequence, b::CardInstanceId id) {
  const auto snap = core.snapshot();
  const auto& hand = snap.players.at(0).hand;
  const auto it =
      std::find_if(hand.begin(), hand.end(),
                   [id](const auto& card) { return card.id == id; });
  Require(it != hand.end(), "play card in hand");
  registry.rule.expected_index = static_cast<std::size_t>(it - hand.begin());
  return Submit(core, sequence, b::PlayCardCommand{id, {}});
}

/***************************************************************************
  函数名称：CheckSelection
  功    能：验证真实挂起、重复选项拒绝、实际移牌及第二次空选择。
  输入参数：无。
  返 回 值：无。
  说    明：最后独立出牌验证上一张牌的选择不会泄漏。
 ***************************************************************************/
void CheckSelection() {
  Registry registry;
  b::BattleSystem core(registry);
  const auto start = core.start(f::Setup({{kChoose, false},
                                          {f::kStrike, true},
                                          {f::kDraw, false},
                                          {kInspect, false}}));
  Require(!start.error && start.update.frame && !start.update.stopped, "start");
  auto update = Play(core, registry, 1, b::CardInstanceId{1});
  Require(update.frame && !update.stopped && core.snapshot().pendingChoice,
          "first choice pending");
  const auto first = core.snapshot().pendingChoice->request;
  const auto version = core.snapshot().stamp.version;
  update = Submit(core, 2,
                  b::ChooseCardsCommand{
                      first, {b::CardInstanceId{2}, b::CardInstanceId{2}}});
  Require(!update.stopped && !update.frame && !update.results.empty() &&
              update.results.front().state == b::CommandState::Rejected &&
              core.snapshot().stamp.version == version &&
              core.snapshot().pendingChoice->request == first,
          "invalid choice must leave original waiting state");
  update = Submit(core, 3,
                  b::ChooseCardsCommand{
                      first, {b::CardInstanceId{3}, b::CardInstanceId{2}}});
  Require(update.frame && !update.stopped && core.snapshot().pendingChoice &&
              core.snapshot().players[0].combatant.block == 1 &&
              core.snapshot().players[0].piles.discard == 2,
          "ordered move and rule execute before second request");
  const auto second = core.snapshot().pendingChoice->request;
  Require(second != first, "new request id");
  update = Submit(core, 4, b::ChooseCardsCommand{second, {}});
  Require(update.frame && !update.stopped && !core.snapshot().pendingChoice &&
              core.snapshot().players[0].combatant.block == 2 &&
              core.snapshot().players[0].piles.exhaust == 0,
          "empty response cannot reuse prior two cards");
  update = Play(core, registry, 5, b::CardInstanceId{4});
  Require(update.frame && !update.stopped &&
              core.snapshot().players[0].combatant.block == 3,
          "new root has clean selection");
}

/***************************************************************************
  函数名称：CheckEmptyAndPosition
  功    能：验证无候选自动跳过及同定义不同实例的实际下标。
  输入参数：无。
  返 回 值：无。
  说    明：位置以当前手牌顺序为准，不依赖洗牌具体排列。
 ***************************************************************************/
void CheckEmptyAndPosition() {
  {
    Registry registry;
    b::BattleSystem core(registry);
    const auto start = core.start(f::Setup({{kEmpty, false}}));
    Require(!start.error && start.update.frame && !start.update.stopped,
            "empty start");
    const auto update = Play(core, registry, 1, b::CardInstanceId{1});
    Require(update.frame && !update.stopped && !core.snapshot().pendingChoice &&
                core.snapshot().players[0].combatant.block == 1,
            "no candidates skips and records empty result");
  }
  {
    Registry registry;
    b::BattleSystem core(registry);
    const auto start =
        core.start(f::Setup({{kInspect, false}, {kInspect, false}}));
    Require(!start.error && start.update.frame && !start.update.stopped,
            "position start");
    const auto hand = core.snapshot().players[0].hand;
    auto update = Play(core, registry, 1, hand.back().id);
    Require(
        update.frame && !update.stopped && registry.rule.expected_index == 1,
        "rightmost index before removal");
    update = Play(core, registry, 2, hand.front().id);
    Require(
        update.frame && !update.stopped && registry.rule.expected_index == 0,
        "same definition but new index");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行 P7 收尾验收。
  输入参数：无。
  返 回 值：成功 0，失败 1。
  说    明：真实测试结果由本机构建后产生。
 ***************************************************************************/
int main() {
  try {
    CheckSelection();
    CheckEmptyAndPosition();
    std::cout << "[PASS] P7 M1/R1/V1\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
