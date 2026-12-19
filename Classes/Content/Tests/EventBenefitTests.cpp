#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicRegistry.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using Id = EventId;
constexpr PlayerId kFirst{11}, kSecond{22};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

// 独立接入两个查询，不要求正式注册表或 AdventureRun 已接上事件收益。
class Registry final : public CardRegistry {
 public:
  const CharacterDefinition* findCharacter(CharacterDefinitionId id) const override {
    return BattleContent().findCharacter(id);
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return BattleContent().findEnemy(id);
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return BattleContent().findEnemyPolicy(id);
  }
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    if (const auto* item = FindEventBenefit(id)) return item;
    return BattleContent().findRelic(id);
  }
  const IContentRule* findRule(ContentRuleId id) const override {
    if (const auto* rule = FindEventBenefitRule(id)) return rule;
    return BattleContent().findRule(id);
  }
};

RelicDefinitionId Benefit(Id event, std::size_t option, bool dragon = false) {
  const auto id = EventBenefitRelic(event, option, dragon);
  Check(id.has_value(), "缺少可执行的事件收益");
  return *id;
}

PlayerSetup Warrior(PlayerId player, std::vector<RelicDefinitionId> relics = {}) {
  constexpr DeckEntry strike{CardId(CardPool::Ironclad, 1), false};
  return {player, kIroncladCharacter, 70, 80, std::vector<DeckEntry>(20, strike), std::move(relics)};
}

struct Fight {
  Registry registry;
  BattleSystem core{registry};
  BattleSnapshot state{};
  std::map<PlayerId, ClientSequence> sequences;

  explicit Fight(std::vector<PlayerSetup> players, EnemyLineup enemies = {}) {
    if (enemies.empty()) enemies.push_back(BossDefinition(StageBoss::Taotie, players.size())->id);
    const auto start = core.start({BattleId{1}, 42, std::move(players), std::move(enemies)});
    Check(!start.error && !start.update.stopped && start.update.frame, "事件遗物装配或开战失败");
    state = start.update.frame->snapshot;
    Check(state.stamp.round == 1 && state.phase == BattlePhase::PlayerAction, "开战未进入首轮行动");
  }

  void Submit(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
          update.results.front().state == CommandState::Resolved, "战斗命令未正常结算");
    state = update.frame->snapshot;
  }

  void Next() {
    const auto round = state.stamp.round;
    Submit(kFirst, EndTurnCommand{});
    if (state.players.size() == 2) Submit(kSecond, EndTurnCommand{});
    Check(state.stamp.round == round + 1, "回合推进错误");
  }
};

int Stacks(const CombatantView& who, StatusTypeId type) {
  for (const auto& status : who.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

void ScopeAndUnsupported() {
  std::set<RelicDefinitionId> ids;
  for (const auto& event : EventCatalog()) {
    for (std::size_t option = 0; option < event.options.size(); ++option) {
      const auto normal = EventBenefitRelic(event.id, option, false);
      const auto dragon = EventBenefitRelic(event.id, option, true);
      Check(event.id >= Id::F01 ? !normal : normal == dragon, "巨龙限定或下场生效范围错误");
      if (!dragon) continue;
      const auto* item = FindEventBenefit(*dragon);
      Check(ids.insert(*dragon).second && item && item->id == *dragon && !item->hooks.empty() &&
            !LookupRelic(*dragon), "合成遗物编号冲突、缺失或进入了普通目录");
    }
    Check(!EventBenefitRelic(event.id, event.options.size(), true), "越界选项发放了收益");
  }
  Check(ids.size() == 16 && !FindEventBenefit(CommonRelic(1)) && !FindEventBenefit(RelicDefinitionId{4001}) &&
        !FindEventBenefitRule(ContentRuleId{5001}) && !FindEventBenefitRule(ContentRuleId{}),
        "合成遗物或规则覆盖了既有编号");
  Check(!EventBenefitRelic(Id::T12, 1, true), "胜利后治疗应只在外层结算");
  Check(!EventBenefitRelic(Id::T11, 1, false) && !EventBenefitRelic(Id::Y07, 1, false) &&
        !EventBenefitRelic(Id::Z07, 1, false) && !EventBenefitRelic(Id::D06, 1, false),
        "洗牌、检索、首次实付返能或攻击重放不能伪造");
  Check(!EventBenefitRelic(Id::F01, 1, true), "不能用固定轮次模拟巨龙招式");
  for (const auto event : {Id::F02, Id::F03, Id::F05}) {
    Check(!EventBenefitRelic(event, 0, true) && !EventBenefitRelic(event, 1, true),
          "特殊牌或阶段专属收益尚不可用");
  }
}

void OpeningBlock() {
  struct Case { Id event; std::size_t option; int amount; };
  for (const auto test : {Case{Id::T04, 2, 8}, Case{Id::T05, 2, 10}, Case{Id::T22, 1, 6},
                          Case{Id::Y05, 1, 5}, Case{Id::D02, 1, 8}}) {
    Fight fight({Warrior(kFirst), Warrior(kSecond, {Benefit(test.event, test.option)})});
    const auto& seats = fight.state.players;
    Check(seats[0].combatant.block == 0 && seats[1].combatant.block == test.amount,
          "首轮清盾后应仅给持有者对应格挡");
    fight.Next();
    Check(seats[0].combatant.hp == 62 && seats[1].combatant.hp == 62 + (test.amount > 8 ? 8 : test.amount) &&
          seats[1].combatant.block == 0, "首轮格挡未实际抵伤或次轮重复发放");
  }
  // 同值、不同来源不能互相覆盖，也不能干扰已有的第二、三轮补给。
  Fight stacked({Warrior(kFirst, {Benefit(Id::T04, 2), Benefit(Id::D02, 1), UncommonRelic(2), RareRelic(13)})});
  for (const int expected : {16, 14, 18, 0}) {
    Check(stacked.state.players[0].combatant.block == expected, "格挡叠加或后续轮次有误");
    if (expected) stacked.Next();
  }
}

void EnergyAndDraw() {
  Fight fight({Warrior(kFirst, {Benefit(Id::Y04, 0), Benefit(Id::Z01, 1), Benefit(Id::T20, 1)}),
               Warrior(kSecond, {Benefit(Id::Z07, 0)})});
  const auto& seats = fight.state.players;
  Check(seats[0].energy == 5 && seats[1].energy == 3 && seats[0].hand.size() == 7 &&
        seats[1].hand.size() == 8 && seats[0].piles.draw == 13 && seats[1].piles.draw == 12,
        "首轮回能、额外抽牌或席位隔离错误");
  fight.Next();
  Check(seats[0].energy == 4 && seats[1].energy == 3 && seats[0].hand.size() == 5 &&
        seats[1].hand.size() == 5, "第二轮只应保留 Z01 的 1 点回能");
  fight.Next();
  Check(seats[0].energy == 3 && seats[1].energy == 3, "第三轮 Z01 应失效");

  Fight dragon({Warrior(kFirst, {Benefit(Id::F01, 0, true), Benefit(Id::T20, 1, true),
                                Benefit(Id::Z07, 0, true), CommonRelic(2)})});
  Check(dragon.state.players[0].energy == 5 && dragon.state.players[0].hand.size() == 10 &&
        dragon.state.players[0].piles.draw == 10, "F01 首轮回能或叠加抽牌上限错误");
  dragon.Next();
  Check(dragon.state.players[0].energy == 3 && dragon.state.players[0].hand.size() == 5,
        "首轮收益改变了后续轮次的基础资源");
}

void OpeningStatuses() {
  Fight fight({Warrior(kFirst, {Benefit(Id::T15, 0), Benefit(Id::Z06, 1)}),
               Warrior(kSecond, {Benefit(Id::F04, 1, true), Benefit(Id::D07, 1)})});
  const auto& seats = fight.state.players;
  const auto enemy = fight.state.enemies.front().combatant;
  Check(Stacks(seats[0].combatant, kStrengthStatus) == 1 && Stacks(seats[1].combatant, kStrengthStatus) == 2 &&
        Stacks(seats[0].combatant, kArtifactStatus) == 1 && Stacks(seats[1].combatant, kArtifactStatus) == 2,
        "开战力量或人工制品层数错误");
  const auto hp = enemy.hp;
  fight.Submit(kSecond, PlayCardCommand{seats[1].hand.front().id, {enemy.id}});
  Check(fight.state.enemies.front().combatant.hp == hp - 8, "F04 刻刃未加到实际打击伤害");
  fight.Next();
  Check(Stacks(seats[0].combatant, kStrengthStatus) == 1 && Stacks(seats[1].combatant, kArtifactStatus) == 2,
        "开战状态不应每轮重发");

  // 美杜莎首轮施加中毒，人工制品应实际抵消而不是仅展示图标。
  Fight shield({Warrior(kFirst, {Benefit(Id::F04, 0, true)}), Warrior(kSecond)},
               {BossDefinition(StageBoss::Medusa, 2)->id});
  Check(Stacks(shield.state.players[0].combatant, kArtifactStatus) == 1, "F04 刻盾缺失");
  shield.Next();
  const auto& players = shield.state.players;
  Check(!Stacks(players[0].combatant, kArtifactStatus) && !Stacks(players[0].combatant, kPoisonStatus) &&
        Stacks(players[1].combatant, kPoisonStatus) == 1, "人工制品未正确消耗或保护了错误席位");

  Fight group({Warrior(kFirst), Warrior(kSecond, {Benefit(Id::D05, 1)})},
              ResolveEncounter({EncounterPool::Weak, 1, 3}, 2).value());
  Check(group.state.enemies.size() == 2 && group.state.players[0].combatant.statuses.empty() &&
        group.state.players[1].combatant.statuses.empty(), "D05 敌方群体效果影响了玩家");
  for (const auto& target : group.state.enemies) {
    Check(Stacks(target.combatant, kWeakStatus) == 1, "D05 应给每个敌人施加一次虚弱");
  }
}
}  // namespace

int main() {
  try {
    ScopeAndUnsupported();
    OpeningBlock();
    EnergyAndDraw();
    OpeningStatuses();
    std::cout << "Event benefit tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
