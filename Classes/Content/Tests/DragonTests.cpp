#include <algorithm>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using Move = DragonMove;

constexpr PlayerId kFirst{7}, kSecond{2};
constexpr int kHp = 1000;  // 有意留能叠力量后，仍能看完完整循环。
constexpr DeckEntry kBreak{CardId(CardPool::Ironclad, 501), true};
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMetal = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);
constexpr auto kKeep = CardId(CardPool::Colorless, 38);
constexpr auto kFill = CardId(CardPool::Colorless, 68);

std::size_t CardsInPiles(const PlayerView& p) {
  return p.hand.size() + p.piles.draw + p.piles.discard + p.piles.exhaust;
}

std::size_t HandCount(const PlayerView& p, CardDefinitionId definition) {
  return static_cast<std::size_t>(std::count_if(p.hand.begin(), p.hand.end(), [=](const auto& card) {
    return card.definition == definition;
  }));
}

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct NoRandom final : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t) override {
    throw std::runtime_error("巨龙不应消耗决策随机数");
  }
};

void DefinitionsAndReplanning() {
  const auto* solo = DragonDefinition(1);
  const auto* duo = DragonDefinition(2);
  Check(solo && duo && !DragonDefinition(0) && !DragonDefinition(5) &&
        DragonDefinition(3) == duo && DragonDefinition(4) == duo && solo->id != duo->id &&
        solo->maxHp == 333 && solo->secondPhaseHp == 333 && duo->maxHp == 333 &&
        duo->secondPhaseHp == 333 && solo->policy == duo->policy, "巨龙定义或生命值错误");
  const auto* policy = FindDragonPolicy(solo->policy);
  Check(policy && !FindBossPolicy(solo->policy) && !FindDragonPolicy(StageBosses().front().solo.policy) &&
        BattleContent().findEnemy(solo->id) == solo && BattleContent().findEnemy(duo->id) == duo &&
        BattleContent().findEnemyPolicy(duo->policy) == policy, "巨龙注册缺失或与阶段 Boss 冲突");

  NoRandom random;
  constexpr EntityId actor{9}, first{8}, second{4};
  EnemyDecisionView view{3, actor, DecisionReason::RoundPlanning, std::nullopt,
                         {{first, 80, 80, 0, {}}, {second, 70, 70, 0, {}}},
                         {{actor, 332, 333, 0, {}}}};
  for (auto reason : {DecisionReason::BoardChanged, DecisionReason::BeforeAction}) {
    view.reason = reason;
    view.phase = 1;
    view.phaseOpeningPending = false;
    view.players[0].hp = 80;
    view.previous = EnemyIntent{static_cast<unsigned>(Move::G3), {first, second}, {}};
    const auto plan = policy->plan(view, random);
    Check(plan.moveId == view.previous->moveId && plan.targetPolicy == EnemyTargetPolicy::Specified &&
          plan.preferredTargets == std::vector<EntityId>{first, second}, "重选应保持招式及席位顺序");
    view.phase = 2;
    view.phaseOpeningPending = true;
    view.players[0].hp = 0;
    const auto opening = policy->plan(view, random);
    Check(opening.moveId == static_cast<unsigned>(Move::W1) &&
          opening.preferredTargets == std::vector<EntityId>{second}, "转阶段应优先于旧意图并过滤死亡席位");
    view.previous = EnemyIntent{opening.moveId, {second}, {}};
    Check(policy->plan(view, random).moveId == opening.moveId, "重规划不能消费 W1");
    view.phaseOpeningPending = false;
    view.previous = EnemyIntent{static_cast<unsigned>(Move::W2), {first, second}, {}};
    const auto retarget = policy->plan(view, random);
    Check(retarget.moveId == view.previous->moveId && retarget.preferredTargets == opening.preferredTargets,
          "同轮重选不能提前从 W2 推进到 W3");
  }
}

PlayerSetup Warrior(PlayerId player, DeckEntry card = kBreak, int hp = kHp) {
  return {player, kIroncladCharacter, hp, kHp, std::vector<DeckEntry>(5, card), {}};
}

// 仅通过正式开战、出牌与结束回合驱动战斗，不写内部生命或阶段标志。
struct Fight {
  BattleSystem core{BattleContent()};
  std::map<PlayerId, ClientSequence> sequences;
  BattleFrame frame{};

  explicit Fight(std::vector<PlayerSetup> players) {
    const auto* dragon = DragonDefinition(players.size());
    Check(dragon != nullptr, "缺少巨龙定义");
    auto start = core.start({BattleId{41}, 17, std::move(players), {dragon->id}});
    if (start.error || start.update.stopped || !start.update.frame) {
      throw std::runtime_error("正式巨龙战开场失败，原因=" +
          std::to_string(start.error ? static_cast<int>(*start.error) : -1) + ", 停止=" +
          std::to_string(start.update.stopped ? static_cast<int>(*start.update.stopped) : -1));
    }
    frame = std::move(*start.update.frame);
    Check(frame.snapshot.enemies.size() == 1 && Enemy().phase == 1 &&
          Enemy().combatant.hp == dragon->maxHp, "初始阶段或生命条错误");
    Expect(Move::G1);
  }

  const EnemyView& Enemy() const { return frame.snapshot.enemies.at(0); }
  void Expect(Move move) const {
    if (!Enemy().intent || Enemy().intent->moveId != static_cast<unsigned>(move)) {
      throw std::runtime_error("第 " + std::to_string(frame.snapshot.stamp.round) + " 轮巨龙应预告 " +
          std::to_string(static_cast<unsigned>(move)) + "，实际 " +
          std::to_string(Enemy().intent ? Enemy().intent->moveId : 0));
    }
    std::vector<EntityId> targets;
    if (move != Move::G4 && move != Move::W3) {
      for (const auto& p : frame.snapshot.players) {
        if (p.combatant.hp > 0) targets.push_back(p.combatant.id);
      }
    }
    Check(Enemy().intent->targets == targets, "巨龙招式目标错误");
    if (move == Move::W1) {
      const auto& previews = Enemy().intent->previews;
      Check(std::none_of(previews.begin(), previews.end(), [](const auto& p) {
        return p.kind == IntentKind::Attack;
      }), "W1 是硬直动作，不应预告攻击");
    }
  }
  void Submit(PlayerId player, BattleCommand command, CommandState expected = CommandState::Resolved) {
    const auto seq = ++sequences[player];
    auto update = core.submit(player, {frame.snapshot.stamp, player, CommandId{seq}, seq, std::move(command)});
    if (update.stopped || !update.frame || update.results.empty() || update.results.front().state != expected) {
      throw std::runtime_error("巨龙战命令未正常结算：轮 " + std::to_string(frame.snapshot.stamp.round) +
          "，序号 " + std::to_string(seq) + "，回执 " +
          std::to_string(update.results.empty() ? -1 : static_cast<int>(update.results.front().error)));
    }
    frame = std::move(*update.frame);
  }
  void RejectTarget(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(player, {frame.snapshot.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && !update.frame && update.results.size() == 1 &&
          update.results.front().state == CommandState::Rejected &&
          update.results.front().error == CommandError::InvalidTarget,
          "受保护的巨龙不得成为目标，且拒绝不能发布资源变更");
  }
  void Play(std::size_t seat, CardDefinitionId definition, bool targeted = true) {
    const auto& p = frame.snapshot.players.at(seat);
    const auto card = std::find_if(p.hand.begin(), p.hand.end(), [=](const auto& c) {
      return c.definition == definition;
    });
    if (card == p.hand.end()) {
      throw std::runtime_error("第 " + std::to_string(frame.snapshot.stamp.round) + " 轮席位 " +
          std::to_string(seat) + " 手牌中没有卡 " + std::to_string(static_cast<unsigned>(definition)));
    }
    Submit(p.player, PlayCardCommand{card->id, targeted ? std::vector<EntityId>{Enemy().combatant.id}
                                                       : std::vector<EntityId>{}});
  }
  void PlayUpTo(std::size_t seat, int count, CardDefinitionId definition, bool targeted = true) {
    for (int n = 0; n < count && !frame.snapshot.outcome && HandCount(frame.snapshot.players[seat], definition); ++n) {
      Play(seat, definition, targeted);
    }
  }
  void PlayThreeEach(CardDefinitionId definition, bool targeted = true) {
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) PlayUpTo(i, 3, definition, targeted);
  }
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) {
      const auto& p = frame.snapshot.players[i];
      if (p.combatant.hp > 0) Submit(p.player, EndTurnCommand{});
    }
    Check(frame.snapshot.stamp.round == round + 1, "巨龙战未正常推进一轮");
  }
  template <typename Event>
  int Count() const {
    int count = 0;
    for (const auto& event : frame.events) {
      if (std::holds_alternative<Event>(event.data)) ++count;
    }
    return count;
  }
};

void RepeatAndRetarget() {
  auto first = Warrior(kFirst, {CardId(CardPool::Ironclad, 206), false}, 2);
  first.permanentDeck.resize(25, first.permanentDeck.front());
  auto second = Warrior(kSecond, {CardId(CardPool::Ironclad, 1), false});
  second.permanentDeck.resize(45, second.permanentDeck.front());  // 不抽回生成的金币，隔离余能测试。
  Fight f({first, second});
  for (int turn = 1; turn <= 4; ++turn) {
    f.Expect(Move::G1);
    if (turn == 2) {
      f.Play(1, CardId(CardPool::Ironclad, 1));
      Check(f.Enemy().combatant.block == 44 && f.Enemy().combatant.hp == 333, "完全格挡不算掉血");
    }
    const auto& players = f.frame.snapshot.players;
    const int greedBlock = 2 * static_cast<int>(players[0].hand.size() + players[1].hand.size());
    f.Next();
    Check(f.Enemy().combatant.block == 30 + greedBlock, "G1 只加一次 30 格挡，新贪婪盾不应被清除");
    for (const auto& p : f.frame.snapshot.players) {
      const int initial = p.player == kFirst ? 25 : 45;
      Check(CardsInPiles(p) == static_cast<unsigned>(initial + 3 * turn), "G1 应逐席发三张金币");
    }
  }
  f.Expect(Move::G2);
  f.Play(0, CardId(CardPool::Ironclad, 206));  // 御血术付血退场，已预告的攻击应当移除第一席。
  Check(f.frame.snapshot.players[0].combatant.hp == 0 && f.Enemy().combatant.maxHp == 333,
        "退场不应缩减巨龙生命");
  f.Expect(Move::G2);
  const int survivingHand = static_cast<int>(f.frame.snapshot.players[1].hand.size());
  f.Next();
  f.Expect(Move::G3);
  Check(f.frame.snapshot.players[1].combatant.hp == kHp - 15 - 52 && f.Enemy().combatant.block == 2 * survivingHand,
        "重选后 G2 应只打存活席位一次，退场玩家不再贡献剩余能量与手牌");
  f.Next();
  Check(CardsInPiles(f.frame.snapshot.players[0]) == 0 && CardsInPiles(f.frame.snapshot.players[1]) == 59,
        "G3 应只给存活席位增加两张金币");
}

void TwoLives(bool duo) {
  std::vector<PlayerSetup> players{Warrior(kFirst)};
  const PotionDefinitionId fire{static_cast<std::uint32_t>(PotionId::FirePotion)};
  if (duo) {
    players.push_back(Warrior(kSecond));
    players.back().potionCapacity = 1;
    players.back().potions = {fire};
  }
  const int seats = static_cast<int>(players.size());
  // 大牌组把两次产出的金币留在弃牌堆，不干扰精确的攻击与过量伤害验证。
  for (auto& p : players) p.permanentDeck.assign(65, kBreak);
  Fight f(std::move(players));
  const auto& s = f.frame.snapshot;
  const auto entity = f.Enemy().combatant.id;
  f.PlayThreeEach(kBreak.definition);
  f.Expect(Move::G1);  // 本轮受损不撤销预告，下一轮退出 G1。
  f.Next();
  f.Expect(Move::G2);
  const auto coinsInDiscard = [&](PlayerId seat) {
    const auto discard = f.core.pileCards(seat, CardZone::Discard);
    return std::count_if(discard.begin(), discard.end(), [](const auto& card) { return card.definition == kCoin; });
  };
  for (const auto& p : s.players) {
    Check(p.piles.discard == 8 && coinsInDiscard(p.player) == 3, "G1 的三张金币应直接进入各自弃牌堆");
  }
  // 双人伤害足以提前转阶段；留出足够生命覆盖完整的 G2/G3/G4。
  f.PlayUpTo(0, duo ? 2 : 3, kBreak.definition);
  const int g2Strength = duo ? 8 : 0;
  f.Next();
  f.Expect(Move::G3);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == kHp - 15 - g2Strength && enemy::Stacks(p.combatant, kFrailStatus) == 1,
          "G2 应对每名玩家造成力量修正后的伤害和 1 层脆弱");
  }
  Check(std::count_if(f.Enemy().intent->previews.begin(), f.Enemy().intent->previews.end(),
                      [](const auto& p) { return p.kind == IntentKind::Attack; }) == 3, "G3 应逐段预告");
  if (!duo) f.Play(0, kBreak.definition);
  const int g3Strength = g2Strength + (duo ? 12 : 4);
  f.Next();
  f.Expect(Move::G4);
  const int afterGreed = kHp - 15 - g2Strength - 3 * (8 + g3Strength);
  for (const auto& p : s.players) {
    int hits = 0, coins = 0;
    for (const auto& event : f.frame.events) {
      if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
          damage && damage->source == entity && damage->target == p.combatant.id) {
        Check(damage->kind == DamageKind::Attack && damage->blockAbsorbed == 0 &&
              damage->hpLost == 8 + g3Strength, "G3 每段都应独立结算 8 点基础伤害和力量");
        ++hits;
      }
      if (const auto* card = std::get_if<CardChangedEvent>(&event.data);
          card && card->player == p.player && card->kind == CardChangeKind::Acquired && card->card.definition == kCoin) {
        Check(hits == 3 && card->zone == CardZone::Discard, "G3 应在三段攻击后向弃牌堆发金币");
        ++coins;
      }
    }
    Check(hits == 3 && coins == 2 && p.combatant.hp == afterGreed && coinsInDiscard(p.player) == 5,
          "G3 每个席位应精确受到三次攻击并获得两枚金币");
  }
  f.Next();
  f.Expect(Move::G2);
  const int strength = g3Strength + 6 * seats + 4;
  Check(f.Enemy().combatant.block == 20 + 10 * seats && enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == strength,
        "G4 应只加一次基础格挡和 4 永久力量，另外保留本轮贪婪盾");

  // 破击+ 对易伤目标每次打 45。此处特意留出不足 45 的血盾，确保致命一段有溢出。
  f.PlayUpTo(0, duo ? 1 : 2, kBreak.definition);
  const auto before = s.stamp;
  Check(f.Enemy().phase == 1 && f.Enemy().combatant.hp + f.Enemy().combatant.block < 45,
        "未构造出第一条生命的过量伤害");
  f.Play(0, kBreak.definition);
  f.Expect(Move::W1);
  constexpr int hp = 333;
  Check(s.stamp.battle == before.battle && s.stamp.round == before.round && !s.outcome &&
        s.phase == BattlePhase::PlayerAction && f.Enemy().phase == 2 && f.Enemy().combatant.id == entity &&
        f.Enemy().combatant.hp == hp && f.Enemy().combatant.maxHp == hp && f.Enemy().combatant.block == 0 &&
        enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == strength &&
        enemy::Stacks(f.Enemy().combatant, kVulnerableStatus) == 0 &&
        enemy::Stacks(f.Enemy().combatant, kDragonTransitionGuardViewStatus) == 1,
        "换阶段应原地满血、净化易伤、保留永久力量并受到当轮保护");
  Check(f.Count<EnemyPhaseChangedEvent>() == 1 && !f.Count<EnemyDiedEvent>() && !f.Count<BattleEndedEvent>(),
        "第一条生命耗尽只应转阶段，不应击杀或结束战斗");
  for (const auto& event : f.frame.events) {
    if (const auto* phase = std::get_if<EnemyPhaseChangedEvent>(&event.data)) {
      Check(phase->enemy == entity && phase->phase == 2 && phase->hp == hp && phase->maxHp == hp,
            "转阶段事件必须指向原实体并记录满血的第二条生命");
    }
  }
  if (duo) {
    const auto guestEnergy = s.players[1].energy;
    const auto guestCard = s.players[1].hand.front().id;
    f.RejectTarget(kSecond, PlayCardCommand{guestCard, {entity}});
    f.RejectTarget(kSecond, UsePotionCommand{fire, {entity}, 0});
    Check(f.Enemy().combatant.hp == hp && s.players[1].energy == guestEnergy &&
          s.players[1].potions == std::vector<PotionDefinitionId>{fire} &&
          enemy::Stacks(f.Enemy().combatant, kVulnerableStatus) == 0,
          "受保护目标不得消耗队友的牌、能量或指定目标药水");
    f.Submit(kFirst, EndTurnCommand{});
    f.Expect(Move::W1);
    Check(s.stamp.round == before.round && !f.Count<DamageAppliedEvent>() && !f.Count<CardChangedEvent>(),
          "只有一个席位准备时不能提前执行 W1");
    f.Submit(kFirst, CancelEndTurnCommand{});
    f.Expect(Move::W1);
  }
  for (const auto& p : s.players) {
    Check(p.combatant.hp == afterGreed && !enemy::Stacks(p.combatant, kWeakStatus) &&
          !enemy::Stacks(p.combatant, kVulnerableStatus), "只预告 W1 时不得提前伤害或施加减益");
  }
  f.Next();
  f.Expect(Move::W2);
  Check(!f.Count<DamageAppliedEvent>() && !f.Count<EnemyPhaseChangedEvent>() &&
        enemy::Stacks(f.Enemy().combatant, kDragonTransitionGuardViewStatus) == 0,
        "W1 不造成伤害，下一玩家轮应解除保护且只转阶段一次");
  for (const auto& p : s.players) {
    Check(p.combatant.hp == afterGreed && enemy::Stacks(p.combatant, kWeakStatus) == 99 &&
          enemy::Stacks(p.combatant, kVulnerableStatus) == 99, "W1 应保持生命不变并施加虚弱和易伤各 99 层");
  }
  f.Play(0, kBreak.definition);
  Check(f.Enemy().combatant.hp == hp - 22 && enemy::Stacks(f.Enemy().combatant, kVulnerableStatus) == 7,
        "保护解除后的攻击应正常扣血并施加易伤");
  f.Next();
  f.Expect(Move::W3);
  const int afterW2 = afterGreed - 2 * ((15 + strength) * 3 / 2);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == afterW2 && HandCount(p, kBurn) == 2 && p.hand.size() == 7,
          "W2 应逐段受力量和易伤修正，另塞两张灼伤但不在当轮扣血");
  }
  f.Next();
  f.Expect(Move::W2);
  for (const auto& p : s.players) Check(p.combatant.hp == afterW2 - 4, "两张灼伤应在下轮结束各造成 2 点伤害");
  Check(f.Enemy().combatant.block == 30 && enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == strength + 3,
        "W3 应只加一次 30 格挡和 3 永久力量，二阶段余能不得加力");
  for (int n = 0; n < 7 && !s.outcome; ++n) {
    f.PlayThreeEach(kBreak.definition);
    if (!s.outcome) f.Next();
  }
  Check(s.phase == BattlePhase::Victory && s.outcome == BattleOutcome::Victory &&
        f.Enemy().combatant.id == entity && f.Enemy().combatant.hp == 0 && !f.Enemy().intent &&
        !f.Count<EnemyPhaseChangedEvent>() && f.Count<EnemyDiedEvent>() == 1 && f.Count<BattleEndedEvent>() == 1,
        "第二条生命耗尽才应发生一次真正击杀和胜利");
}

void CoinConversionAndOverflow() {
  auto warrior = Warrior(kFirst);
  warrior.permanentDeck.assign(35, kBreak);
  PlayerSetup keeper{kSecond, kIroncladCharacter, kHp, kHp, std::vector<DeckEntry>(16, {kCoin, false}), {}};
  keeper.permanentDeck.insert(keeper.permanentDeck.end(), 8, {kKeep, false});
  keeper.permanentDeck.insert(keeper.permanentDeck.end(), 6, {kFill, false});
  keeper.relics.push_back(*EventBenefitRelic(EventId::F05, 0, true));  // 开场净化+，不用模拟金币自行消耗。
  Fight f({warrior, keeper});
  const auto player = [&]() -> const PlayerView& { return f.frame.snapshot.players.at(1); };
  const auto firstHand = player().hand;
  const auto coin = std::find_if(firstHand.begin(), firstHand.end(), [](const auto& c) { return c.definition == kCoin; });
  Check(coin != firstHand.end() && firstHand.front().definition == CardId(CardPool::Colorless, 10), "缺少净化或金币");
  f.Submit(kSecond, PlayCardCommand{firstHand.front().id, {}}, CommandState::WaitingForInput);
  Check(f.frame.snapshot.pendingChoice.has_value(), "净化未要求选牌");
  f.Submit(kSecond, ChooseCardsCommand{f.frame.snapshot.pendingChoice->request, {coin->id}});
  for (int round = 1; round <= 4; ++round) {
    f.PlayUpTo(0, round <= 2 ? 3 : round == 3 ? 1 : 2, kBreak.definition);
    f.Next();
  }
  f.Play(1, kKeep, false);
  const auto before = player();
  const auto draw = f.core.pileCards(kSecond, CardZone::Draw);
  const auto exhaust = f.core.pileCards(kSecond, CardZone::Exhaust);
  const auto hasCoin = [](const auto& cards) {
    return std::any_of(cards.begin(), cards.end(), [](const auto& c) { return c.definition == kCoin; });
  };
  Check(hasCoin(before.hand) && draw.size() == 5 && hasCoin(draw) && exhaust.size() == 2 && hasCoin(exhaust),
        "未在手牌、抽牌堆和消耗堆布置金币");
  f.PlayUpTo(0, 2, kBreak.definition);
  f.Expect(Move::W1);
  const auto discard = f.core.pileCards(kSecond, CardZone::Discard);
  Check(hasCoin(discard) && hasCoin(f.core.pileCards(kSecond, CardZone::Draw)) &&
        HandCount(player(), kCoin) == HandCount(before, kCoin), "第一条生命耗尽不能提前转化金币");
  f.Next();
  f.Expect(Move::W2);
  const auto& hand = player().hand;
  Check(!f.Count<PileReshuffledEvent>() && hand.size() == before.hand.size() + 5 &&
        player().piles.exhaust == 2 && player().piles.draw == 0 &&
        player().piles.discard == before.piles.discard && !HandCount(player(), kCoin),
        "W1 应原位转化并保留消耗堆，不能挪牌或洗牌");
  for (std::size_t i = 0; i < before.hand.size(); ++i) {
    const auto& card = before.hand[i];
    Check(hand[i].id == card.id && hand[i].definition == (card.definition == kCoin ? kMetal : card.definition),
          "手牌金币转化更改了牌实例或相对顺序");
  }
  const auto checkConverted = [](const auto& prior, auto first, auto last) {
    for (const auto& card : prior) {
      Check(std::any_of(first, last, [&](const auto& after) {
        return after.id == card.id && after.definition == (card.definition == kCoin ? kMetal : card.definition);
      }), "W1 改变了牌堆实例或漏掉金币转化");
    }
  };
  checkConverted(draw, hand.begin() + before.hand.size(), hand.end());
  const auto meltedDiscard = f.core.pileCards(kSecond, CardZone::Discard);
  checkConverted(discard, meltedDiscard.begin(), meltedDiscard.end());
  const auto afterExhaust = f.core.pileCards(kSecond, CardZone::Exhaust);
  Check(afterExhaust.size() == 2 && std::any_of(afterExhaust.begin(), afterExhaust.end(), [&](const auto& c) {
          return c.id == coin->id && c.definition == kCoin;
        }), "W1 不得转化已经消耗的金币");
  const int strength = enemy::Stacks(f.Enemy().combatant, kStrengthStatus);
  f.Play(1, kKeep, false);
  f.Play(1, kFill, false);  // 正式抽牌洗入旧弃牌，并达到手牌上限；本回合结束保留整手牌。
  Check(f.Count<CardDrawnEvent>() == 3 && enemy::Stacks(f.Enemy().combatant, kTemporaryStrengthStatus) == 0,
        "二阶段实际额外抽三张也不应增加临时力量");
  const auto full = player();
  Check(full.hand.size() == 10, "未将手牌填满以验证灼伤溢出");
  f.Next();
  f.Expect(Move::W3);
  Check(player().hand.size() == 10 && !HandCount(player(), kBurn) && player().piles.discard == full.piles.discard + 2 &&
        player().piles.draw == full.piles.draw && enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == strength,
        "W2 遇满手应将两张灼伤写入弃牌堆，不挤占或多抽牌，余能也不再加力");
  const auto overflow = f.core.pileCards(kSecond, CardZone::Discard);
  Check(std::count_if(overflow.begin(), overflow.end(), [](const auto& c) { return c.definition == kBurn; }) == 2 &&
        std::equal(full.hand.begin(), full.hand.end(), player().hand.begin(),
                   [](const auto& a, const auto& b) { return a.id == b.id; }),
        "W2 满手时弃牌堆应收到两张灼伤、手牌实例与顺序不变");
}

void GreedPower() {
  constexpr auto drawOne = CardId(CardPool::Colorless, 4);
  auto first = Warrior(kFirst);
  first.permanentDeck[0] = {kFill, false};
  auto second = Warrior(kSecond, {drawOne, false});
  second.permanentDeck.push_back({drawOne, false});
  Fight f({first, second});
  const auto temp = [&] { return enemy::Stacks(f.Enemy().combatant, kTemporaryStrengthStatus); };
  const auto power = [&] { return enemy::Stacks(f.Enemy().combatant, kStrengthStatus); };
  Check(temp() == 0 && power() == 0, "常规抽牌不能给贪婪增加力量");
  f.Play(0, kFill, false);
  Check(temp() == 0 && !f.Count<CardDrawnEvent>(), "请求额外抽牌但没有抽到牌，不得增加临时力量");
  f.Submit(kFirst, EndTurnCommand{});
  Check(temp() == 0 && power() == 0 && f.Enemy().combatant.block == 0, "仅准备不能提前结算余能和手牌");
  f.Play(1, drawOne, false);
  Check(temp() == 0 && f.Count<CardDrawnEvent>() == 1, "额外实抽不再增加临时力量");
  f.Submit(kFirst, CancelEndTurnCommand{});
  Check(temp() == 0 && power() == 0 && f.frame.snapshot.players[0].energy == 2 && f.Enemy().combatant.block == 0,
        "撤销准备不得提前结算余能或手牌格挡");
  f.Next();
  Check(temp() == 0 && power() == 10 && f.Enemy().combatant.block == 48,
        "提交时两席余能 2+3 各加双倍永久力量，手牌 4+5 各加双倍格挡并叠加 G1 的 30 格挡");

  constexpr auto cloak = CardId(CardPool::Silent, 113);
  constexpr auto shiv = CardId(CardPool::Special, 2);
  Fight generated({{kFirst, kSilentCharacter, kHp, kHp, std::vector<DeckEntry>(5, {cloak, true}), {}}});
  generated.Play(0, cloak, false);
  Check(HandCount(generated.frame.snapshot.players[0], shiv) == 2 && !generated.Count<CardDrawnEvent>() &&
        enemy::Stacks(generated.Enemy().combatant, kTemporaryStrengthStatus) == 0,
        "直接生成到手牌的两张小刀不能按额外抽牌加力");
}

void PoisonOpening() {
  // 每轮三张致命毒药+，行动前毒伤依次为 21、41、61、81、101、121，第六次转阶段。
  constexpr auto poison = CardId(CardPool::Silent, 114);
  constexpr auto shine = CardId(CardPool::Colorless, 5);
  PlayerSetup hunter{kFirst, kSilentCharacter, kHp, kHp, std::vector<DeckEntry>(30, {poison, true}), {}};
  hunter.permanentDeck[3] = {shine, false};  // 固定种子下在第 5 轮抽到零费亮剑。
  Fight f({hunter});
  for (int round = 1; round <= 6; ++round) {
    f.PlayThreeEach(poison);
    if (round == 5) {
      f.Play(0, shine);
      Check(enemy::Stacks(f.Enemy().combatant, kTemporaryStrengthStatus) == 0 &&
            enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == 4,
            "额外抽牌不改变已有永久力量，也不增加临时力量");
    }
    Check(enemy::Stacks(f.Enemy().combatant, kPoisonDamagePreviewViewStatus) ==
          std::min(f.Enemy().combatant.hp, enemy::Stacks(f.Enemy().combatant, kPoisonStatus)),
          "转阶段前中毒预览不得超过第一条生命的剩余 HP");
    f.Next();
  }
  f.Expect(Move::W2);
  const auto& player = f.frame.snapshot.players[0].combatant;
  const auto entity = f.Enemy().combatant.id;
  bool transitioned = false;
  int openingDebuffs = 0;
  for (const auto& event : f.frame.events) {
    if (const auto* change = std::get_if<EnemyPhaseChangedEvent>(&event.data)) {
      transitioned = change->enemy == entity && change->phase == 2 && change->hp == 333;
    }
    if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data)) {
      Check(damage->target != player.id, "毒伤转阶段当次只执行 W1，不得攻击玩家");
    }
    if (const auto* status = std::get_if<StatusChangedEvent>(&event.data);
        status && status->target == player.id && (status->status == kWeakStatus || status->status == kVulnerableStatus)) {
      Check(transitioned && status->stacks == 99, "行动前毒伤应先转阶段，再实际结算 W1 减益");
      ++openingDebuffs;
    }
  }
  Check(transitioned && openingDebuffs == 2 && f.Count<EnemyPhaseChangedEvent>() == 1 && !f.Count<EnemyDiedEvent>() &&
        f.Enemy().phase == 2 && f.Enemy().combatant.hp == 333 && f.Enemy().combatant.block == 0 && player.hp == kHp - 58 &&
        enemy::Stacks(f.Enemy().combatant, kTemporaryStrengthStatus) == 0 &&
        enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == 4 &&
        enemy::Stacks(f.Enemy().combatant, kPoisonStatus) == 0 &&
        enemy::Stacks(f.Enemy().combatant, kPoisonDamagePreviewViewStatus) == 0 &&
        enemy::Stacks(f.Enemy().combatant, kDragonTransitionGuardViewStatus) == 0 &&
        enemy::Stacks(player, kWeakStatus) == 99 && enemy::Stacks(player, kVulnerableStatus) == 99,
        "行动前毒伤换阶段必须当次执行 W1，而不是跳过或执行旧意图");
}
}  // namespace

int main() {
  try {
    DefinitionsAndReplanning();
    RepeatAndRetarget();
    TwoLives(false);
    TwoLives(true);
    CoinConversionAndOverflow();
    GreedPower();
    PoisonOpening();
    std::cout << "[PASS] 巨龙单双人双阶段、七招、目标重选、金币转化、灼伤溢出、贪婪加力与最终击杀\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
