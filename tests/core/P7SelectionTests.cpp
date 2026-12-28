/***************************************************************************
  文件名称：P7SelectionTests.cpp
  功    能：检查卡牌选择、回应及恢复。
  调用关系：独立CTest；使用真实BattleSystem、真实挂起与恢复。
  说    明：测试专用规则只读，不参与正式卡库或修改Core状态。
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
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：ProbeRule
  功    能：通过格挡数值观测本次真实选择和手牌原下标。
  说    明：参数0检查选择顺序；1检查选零张；2检查新链无旧结果；3检查无候选；每次执行都验证原下标。
 ***************************************************************************/
class ProbeRule final : public b::IContentRule {
 public:
  std::size_t expected_index = 0;  // 仅测试夹具配置，正式规则不得保存权威状态。

  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：32 位有符号整数列表参数。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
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
  说    明：不继承final夹具，使用组合；正式定义仍由B维护。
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
    说    明：选择以紧邻的Request/Move对表达。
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
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：以 base.findCard(id) 为依据。
   ***************************************************************************/
  const b::CardDefinition* findCard(b::CardDefinitionId id) const override {
    return base.findCard(id);
  }
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的b角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：以 base.findCharacter(id) 为依据。
   ***************************************************************************/
  const b::CharacterDefinition* findCharacter(
      b::CharacterDefinitionId id) const override {
    return base.findCharacter(id);
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 base.findRelic(id) 为依据。
   ***************************************************************************/
  const b::RelicDefinition* findRelic(b::RelicDefinitionId id) const override {
    return base.findRelic(id);
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的b敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const b::EnemyDefinition* findEnemy(b::EnemyDefinitionId id) const override {
    return base.findEnemy(id);
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的b敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：以 base.findEnemyPolicy(id) 为依据。
   ***************************************************************************/
  const b::IEnemyPolicy* findEnemyPolicy(b::EnemyPolicyId id) const override {
    return base.findEnemyPolicy(id);
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的b内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRule 接口。
   ***************************************************************************/
  const b::IContentRule* findRule(b::ContentRuleId id) const override {
    return id == kProbeRule ? &rule : nullptr;
  }
};

/***************************************************************************
  函数名称：Submit
  功    能：向被测接口提交操作。
  输入参数：core：执行战斗规则的核心对象；sequence：消息序号；command：待提交的战斗操作。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：处理过程中调用 core.snapshot、core.submit。
 ***************************************************************************/
b::BattleUpdate Submit(b::BattleSystem& core, std::uint64_t sequence,
                       b::BattleCommand command) {
  const auto snap = core.snapshot();
  return core.submit(f::kA, {snap.stamp, f::kA, b::CommandId{sequence},
                             sequence, std::move(command)});
}
/***************************************************************************
  函数名称：Play
  功    能：在测试战斗中打出指定卡牌。
  输入参数：core：执行战斗规则的核心对象；registry：供查找定义和规则的内容注册表；sequence：消息序号；
            id：卡牌实例编号。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：处理过程中调用 core.snapshot、Require、Submit。
 ***************************************************************************/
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
  功    能：检查卡牌选择、回应及恢复。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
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
