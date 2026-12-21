#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Dragon.h"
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
  BattleSystem core{BattleContent()};
  BattleSnapshot state{};
  std::vector<BattleEvent> events;
  std::map<PlayerId, ClientSequence> sequences;

  explicit Fight(std::vector<PlayerSetup> players, EnemyLineup enemies = {}) {
    if (enemies.empty()) enemies = BossLineup(StageBoss::Taotie, players.size());
    const auto start = core.start({BattleId{1}, 42, std::move(players), std::move(enemies)});
    Check(!start.error && !start.update.stopped && start.update.frame, "事件遗物装配或开战失败");
    state = start.update.frame->snapshot;
    events = start.update.frame->events;
    Check(state.stamp.round == 1 && state.phase == BattlePhase::PlayerAction, "开战未进入首轮行动");
  }

  void Submit(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
          update.results.front().state == CommandState::Resolved, "战斗命令未正常结算");
    state = update.frame->snapshot;
    events = update.frame->events;
  }

  void Next() {
    const auto round = state.stamp.round;
    Submit(kFirst, EndTurnCommand{});
    if (state.players.size() == 2) Submit(kSecond, EndTurnCommand{});
    Check(state.stamp.round == round + 1, "回合推进错误");
  }

  void Expect(DragonMove move) const {
    const auto& intent = state.enemies.front().intent;
    Check(intent && intent->moveId == static_cast<unsigned>(move), "巨龙未预告预期招式");
  }

  void Play(std::size_t seat, CardDefinitionId definition, bool targeted = false) {
    const auto& p = state.players.at(seat);
    const auto card = std::find_if(p.hand.begin(), p.hand.end(), [=](const auto& c) {
      return c.definition == definition;
    });
    Check(card != p.hand.end(), "手牌中没有待测试的卡牌");
    Submit(p.player, PlayCardCommand{card->id, targeted ? std::vector{state.enemies.front().combatant.id}
                                                      : std::vector<EntityId>{}});
  }

  std::vector<DamageAppliedEvent> Damage(std::size_t seat, DamageKind kind) const {
    std::vector<DamageAppliedEvent> hits;
    for (const auto& event : events) {
      if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
          hit && hit->target == state.players.at(seat).combatant.id && hit->kind == kind) hits.push_back(*hit);
    }
    return hits;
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
      Check(event.id >= Id::F01 ? !normal && dragon.has_value() : normal == dragon,
            "巨龙两个分支应全部开放且仅限巨龙，其他收益仍适用普通下场战斗");
      if (!dragon) continue;
      const auto* item = FindEventBenefit(*dragon);
      const auto effect = event.id == Id::F01 && option == 1 ? DragonRelicEffect::G2Shield
          : event.id == Id::F02 && option == 1 ? DragonRelicEffect::Seal
          : event.id == Id::F03 && option == 0 ? DragonRelicEffect::W1Shield
          : event.id == Id::F03 && option == 1 ? DragonRelicEffect::EndHandGuard : DragonRelicEffect::None;
      Check(ids.insert(*dragon).second && item && item->id == *dragon && item->dragonEffect == effect &&
            item->hooks.empty() == (effect != DragonRelicEffect::None) &&
            BattleContent().findRelic(*dragon) == item && !LookupRelic(*dragon),
            "合成遗物编号冲突、触发方式错误或进入了普通目录");
    }
    Check(!EventBenefitRelic(event.id, event.options.size(), true), "越界选项发放了收益");
  }
  Check(ids.size() == 23 && !FindEventBenefit(CommonRelic(1)) && !FindEventBenefit(RelicDefinitionId{4001}) &&
        !FindEventBenefitRule(ContentRuleId{5001}) && !FindEventBenefitRule(ContentRuleId{}),
        "合成遗物或规则覆盖了既有编号");
  Check(!EventBenefitRelic(Id::T12, 1, true), "胜利后治疗应只在外层结算");
  Check(!EventBenefitRelic(Id::T11, 1, false) && !EventBenefitRelic(Id::Y07, 1, false) &&
        !EventBenefitRelic(Id::Z07, 1, false) && !EventBenefitRelic(Id::D06, 1, false),
        "洗牌、检索、首次实付返能或攻击重放不能伪造");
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
    Check(seats[0].combatant.hp == 60 && seats[1].combatant.hp == 60 + std::min(10, test.amount) &&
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
                                Benefit(Id::Z07, 0, true), CommonRelic(2)})}, {DragonDefinition(1)->id});
  Check(dragon.state.players[0].energy == 5 && dragon.state.players[0].hand.size() == 10 &&
        dragon.state.players[0].piles.draw == 10, "F01 首轮回能或叠加抽牌上限错误");
  dragon.Next();
  Check(dragon.state.players[0].energy == 3 && dragon.state.players[0].hand.size() == 5,
        "首轮收益改变了后续轮次的基础资源");
}

void OpeningStatuses() {
  Fight fight({Warrior(kFirst, {Benefit(Id::T15, 0), Benefit(Id::Z06, 1)}),
               Warrior(kSecond, {Benefit(Id::F04, 1, true), Benefit(Id::D07, 1)})},
              {DragonDefinition(2)->id});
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

  // 美杜莎不再施毒。用 S06 的毒液，在相同站位对照人工制品的实际抵消和中毒扣血。
  const auto leech = ResolveEncounter({EncounterPool::Strong, 2, 2}, 2).value();
  Fight shield({Warrior(kFirst, {Benefit(Id::Z06, 1)}), Warrior(kSecond)}, leech);
  Fight exposed({Warrior(kFirst), Warrior(kSecond, {Benefit(Id::Z06, 1)})}, leech);
  shield.Next();
  exposed.Next();
  const auto& guarded = shield.state.players[0].combatant;
  const auto& poisoned = exposed.state.players[0].combatant;
  Check(!Stacks(guarded, kArtifactStatus) && !Stacks(guarded, kPoisonStatus) && guarded.hp == 59 &&
        Stacks(poisoned, kPoisonStatus) == 2 && poisoned.hp == 56 &&
        Stacks(exposed.state.players[1].combatant, kArtifactStatus) == 1 &&
        !Stacks(exposed.state.players[1].combatant, kPoisonStatus), "人工制品未正确消耗或保护了错误席位");

  Fight group({Warrior(kFirst), Warrior(kSecond, {Benefit(Id::D05, 1)})},
              ResolveEncounter({EncounterPool::Weak, 1, 3}, 2).value());
  Check(group.state.enemies.size() == 2 && group.state.players[0].combatant.statuses.empty() &&
        group.state.players[1].combatant.statuses.empty(), "D05 敌方群体效果影响了玩家");
  for (const auto& target : group.state.enemies) {
    Check(Stacks(target.combatant, kWeakStatus) == 1, "D05 应给每个敌人施加一次虚弱");
  }
}

constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMetal = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);
constexpr auto kBreak = CardId(CardPool::Ironclad, 501);

PlayerSetup DragonSeat(PlayerId player, std::vector<RelicDefinitionId> relics = {},
                       DeckEntry card = {kBreak, true}) {
  // 已知牌序构成的 Core 夹具；全程由真实出牌击穿第一条生命，不修改阶段或运行时状态。
  return {player, kIroncladCharacter, 1000, 1000, std::vector<DeckEntry>(65, card), std::move(relics)};
}

void AttackGreed(Fight& fight, std::size_t seat, int count = 3) {
  for (int i = 0; i < count && fight.state.enemies.front().phase == 1; ++i) fight.Play(seat, kBreak, true);
}

void CheckDragonHit(const Fight& fight, std::size_t seat, int base, int block) {
  const auto hits = fight.Damage(seat, DamageKind::Attack);
  const auto& boss = fight.state.enemies.front().combatant;
  const int raw = base + Stacks(boss, kStrengthStatus);
  Check(hits.size() == 1 && hits.front().source == boss.id && hits.front().blockAbsorbed == block &&
        hits.front().hpLost == raw - block, "巨龙单段攻击未按指定席位的格挡实际结算");
}

void G2ShieldAndArtifact() {
  Fight fight({DragonSeat(kFirst, {Benefit(Id::F01, 1, true), Benefit(Id::F04, 0, true)}),
               DragonSeat(kSecond, {Benefit(Id::F03, 0, true)})}, {DragonDefinition(2)->id});
  Check(fight.state.players[0].combatant.block == 0 &&
        Stacks(fight.state.players[0].combatant, kArtifactStatus) == 1, "F01 不应在首轮提前发盾；F04 刻盾缺失");
  AttackGreed(fight, 0, 1);  // 留 2 能量使 G2 穿盾，精确区分 18 盾与只挡基础伤害。
  AttackGreed(fight, 1);
  fight.Expect(DragonMove::G1);
  fight.Next();
  fight.Expect(DragonMove::G2);
  AttackGreed(fight, 0);
  AttackGreed(fight, 1);
  fight.Next();
  CheckDragonHit(fight, 0, 15, 18);
  CheckDragonHit(fight, 1, 15, 0);
  Check(!Stacks(fight.state.players[0].combatant, kArtifactStatus) &&
        !Stacks(fight.state.players[0].combatant, kFrailStatus) &&
        Stacks(fight.state.players[1].combatant, kFrailStatus) == 1,
        "F04 刻盾应仅消耗自身人工制品，抵消 G2 的脆弱");

  fight.Expect(DragonMove::G3);
  fight.Next();
  fight.Expect(DragonMove::G4);
  fight.Next();
  fight.Expect(DragonMove::G2);
  fight.Next();
  CheckDragonHit(fight, 0, 15, 0);
  CheckDragonHit(fight, 1, 15, 0);
  AttackGreed(fight, 0);
  fight.Expect(DragonMove::W1);
  fight.Next();
  CheckDragonHit(fight, 0, 40, 0);
  CheckDragonHit(fight, 1, 40, 20);
}

std::vector<CardView> PileCopies(const Fight& fight, PlayerId player, CardDefinitionId definition) {
  std::vector<CardView> cards;
  for (const auto zone : {CardZone::Hand, CardZone::Draw, CardZone::Discard}) {
    for (const auto& card : fight.core.pileCards(player, zone)) {
      if (card.definition == definition) cards.push_back(card);
    }
  }
  return cards;
}

void W1FallbackAndSeal() {
  // 同时装备同一事件的两个收益只是为了布置对照牌与开场能量，不走冒险投票。
  Fight fight({DragonSeat(kFirst, {Benefit(Id::F01, 0, true), Benefit(Id::F01, 1, true)}),
               DragonSeat(kSecond, {Benefit(Id::F02, 0, true), Benefit(Id::F02, 1, true)})}, {DragonDefinition(2)->id});
  fight.Play(1, kCoin);
  const auto consumed = fight.core.pileCards(kSecond, CardZone::Exhaust);
  Check(consumed.size() == 1 && consumed.front().definition == kCoin, "缺少已消耗金币对照");
  AttackGreed(fight, 0, 5);
  AttackGreed(fight, 1);
  fight.Next();
  fight.Expect(DragonMove::G2);
  AttackGreed(fight, 0);
  AttackGreed(fight, 1);
  fight.Expect(DragonMove::W1);  // G2 尚未执行，第一条生命归零不提前转换或移出金币。
  const auto untouched = PileCopies(fight, kFirst, kCoin);
  const auto sealed = PileCopies(fight, kSecond, kCoin);
  Check(untouched.size() == 3 && sealed.size() == 3 && PileCopies(fight, kSecond, kMetal).empty(),
        "W1 执行前两席应各保留 G1 实际发放的三枚金币");
  fight.Next();
  fight.Expect(DragonMove::W2);
  CheckDragonHit(fight, 0, 40, 18);
  CheckDragonHit(fight, 1, 40, 0);
  const auto metal = PileCopies(fight, kFirst, kMetal);
  const auto remaining = PileCopies(fight, kSecond, kMetal);
  const auto exhausted = fight.core.pileCards(kSecond, CardZone::Exhaust);
  Check(metal.size() == untouched.size() && remaining.size() == 1 && remaining.front().id == sealed.back().id &&
        std::equal(metal.begin(), metal.end(), untouched.begin(), [](const auto& a, const auto& b) {
          return a.id == b.id;
        }) && PileCopies(fight, kFirst, kCoin).empty() && PileCopies(fight, kSecond, kCoin).empty() &&
        exhausted.size() == 1 && exhausted.front().id == consumed.front().id && exhausted.front().definition == kCoin,
        "封住浇口只移出持有者前两枚金币而不触发消耗，其余原位转化，已消耗金币不变");
}

void EndHandGuard() {
  Fight fight({DragonSeat(kFirst), DragonSeat(kSecond, {Benefit(Id::F03, 1, true)}, {kMetal, false})},
              {DragonDefinition(2)->id});
  const auto endHand = [&](int expectedBlock) {
    std::vector<int> damage;
    for (const auto& card : fight.state.players[1].hand) {
      if (card.definition == kMetal) damage.push_back(5);
      if (card.definition == kBurn) damage.push_back(2);
    }
    Check(damage.size() >= 2, "夹具未留下足够状态牌验证逐张扣盾");
    fight.Next();
    const auto hits = fight.Damage(1, DamageKind::NonAttack);
    Check(hits.size() == damage.size(), "愤怒手牌伤害应逐张结算");
    for (std::size_t i = 0; i < hits.size(); ++i) {
      const auto absorbed = std::min(expectedBlock, damage[i]);
      Check(hits[i].blockAbsorbed == absorbed && hits[i].hpLost == damage[i] - absorbed,
            "薄衬应在手牌伤害前给足 7 盾，且只在愤怒的前三次结算发放");
      expectedBlock -= absorbed;
    }
    Check(expectedBlock == 0, "手牌伤害未用尽预期格挡");
  };
  for (int i = 0; i < 8 && fight.state.enemies.front().phase == 1; ++i) {
    AttackGreed(fight, 0);
    if (fight.state.enemies.front().phase == 1) endHand(0);
  }
  fight.Expect(DragonMove::W1);
  for (int expected : {7, 7, 7, 0}) endHand(expected);
}

void HollowCrown() {
  // 破击+ 单段 30；首轮两次打击均穿盾，但仅首段达标触发空冠。
  Fight fight({DragonSeat(kFirst, {RelicDefinitionId{4008}}), DragonSeat(kSecond)},
              {DragonDefinition(2)->id});
  fight.Play(0, kBreak, true);
  Check(Stacks(fight.state.enemies.front().combatant, kTemporaryStrengthStatus) == 2 &&
        fight.state.players[0].hand.size() == 6 && fight.state.players[1].hand.size() == 5,
        "空冠真实额外抽两张且仅给持有者，贪婪应获得两点临时力量");
  fight.Play(0, kBreak, true);
  Check(Stacks(fight.state.enemies.front().combatant, kTemporaryStrengthStatus) == 2 &&
        fight.state.players[0].hand.size() == 5, "空冠只能触发一次");
}

void TemporaryOpeningCards() {
  struct Case { Id event; std::size_t option; DeckEntry card; };
  for (const auto test : {Case{Id::F02, 0, {kCoin, false}},
                          Case{Id::F05, 0, {CardId(CardPool::Colorless, 10), true}},
                          Case{Id::F05, 1, {CardId(CardPool::Colorless, 12), false}}}) {
    Fight fight({DragonSeat(kFirst, {Benefit(test.event, test.option, true)}), DragonSeat(kSecond)},
                {DragonDefinition(2)->id});
    const auto& hand = fight.state.players[0].hand;
    Check(hand.size() == 6 && fight.state.players[1].hand.size() == 5, "临时牌只能加入持有者的手牌一次");
    const auto& granted = test.event == Id::F02 ? hand.back() : hand.front();
    Check(granted.definition == test.card.definition && granted.upgraded == test.card.upgraded &&
          granted.energyCost == 0 && fight.state.players[0].piles.draw == 60 &&
          !Stacks(fight.state.enemies.front().combatant, kTemporaryStrengthStatus),
          "应只生成一张正确形态的临时牌，F05 在正常抽牌前、F02 在正常抽牌后入手");
    int drawn = 0;
    for (const auto& event : fight.events) {
      if (const auto* draw = std::get_if<CardDrawnEvent>(&event.data); draw && draw->player == kFirst) {
        Check(draw->card.id != granted.id, "事件生成牌不算抽牌");
        ++drawn;
      }
    }
    Check(drawn == 5, "生成牌不改变首轮正常抽牌");
    if (test.event == Id::F02) {
      fight.Play(0, kCoin);
      Check(fight.state.players[0].energy == 5 && fight.state.players[0].piles.exhaust == 1,
            "首轮金币应能实际打出、回两点能量并消耗");
    } else if (!test.card.upgraded) {
      fight.Play(0, test.card.definition);
      Check(fight.state.players[0].energy == 3 && fight.state.players[0].hand.size() == 8 &&
            fight.state.players[0].piles.exhaust == 1 &&
            Stacks(fight.state.enemies.front().combatant, kTemporaryStrengthStatus) == 3,
            "临时战略大师应实际零费抽三张、消耗，并给贪婪增加三点临时力量");
    }
    fight.Next();
    Check(fight.state.players[0].hand.size() == (test.card.upgraded ? 6u : 5u) &&
          std::count_if(fight.state.players[0].hand.begin(), fight.state.players[0].hand.end(),
                        [&](const auto& card) { return card.definition == test.card.definition; }) ==
              (test.card.upgraded ? 1 : 0),
          "临时牌次轮不得重发；未打出的净化+应按自身保留规则留手");
  }
}
}  // namespace

int main() {
  try {
    ScopeAndUnsupported();
    OpeningBlock();
    EnergyAndDraw();
    OpeningStatuses();
    G2ShieldAndArtifact();
    W1FallbackAndSeal();
    EndHandGuard();
    HollowCrown();
    TemporaryOpeningCards();
    std::cout << "Event benefit tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
