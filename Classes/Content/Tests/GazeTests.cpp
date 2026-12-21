#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Content/BattleContent.h"
#include "Content/CardRewards.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr auto kGaze = CardId(CardPool::Special, 6);
constexpr auto kStrike = CardId(CardPool::Ironclad, 1);
constexpr auto kEye = BossRelicId(StageBoss::Medusa, 1);
constexpr auto kBell = BossRelicId(StageBoss::Giant, 2);
constexpr PlayerId kA{1}, kB{2};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void CheckGenerationGate() {
  const auto* card = FindCardInfo(kGaze);
  const auto* def = BattleContent().findCard(kGaze);
  Check(card && card->kind == CardKind::Skill && card->rarity == Rarity::Special &&
        !card->IsCharacterReward(true) && !card->IsCharacterReward(false) &&
        !NextCardUpgrade({kGaze}) && TransformCandidates(kGaze, false).empty() &&
        TransformCandidates(kGaze, true).empty(), "直视不是永久奖励、升级或变化目标");
  Check(def && !def->upgraded && def->base.retain && !def->base.ethereal &&
        def->base.exhaustOnPlay && def->base.energyCost == 0 && def->base.afterDrawGeneration,
        "直视只能发布零费、保留、消耗的基础形态");

  const auto allowed = [](PrimitiveEffect effect, HookPoint point = HookPoint::AfterNormalDraw,
                          TargetBinding target = TargetBinding::Actor) {
    auto result = RuntimeEffectSystem::Resolve({PrimitiveEffectSpec{target, std::move(effect)}},
        EntityId{1}, {}, &BattleContent(), point);
    return !std::holds_alternative<ActionFault>(result);
  };
  const GenerateCardsSpec gaze{{{kGaze, false}}};
  Check(allowed(gaze), "应允许抽后生成一张本人直视");
  for (auto hook : {HookPoint::BattleStarted, HookPoint::TurnStarting,
                    HookPoint::CardResolved, HookPoint::TurnEnding}) {
    Check(!allowed(gaze, hook), "不可在其他钩子中造牌");
  }
  Check(!allowed(gaze, HookPoint::AfterNormalDraw, TargetBinding::AllLivingPlayers) &&
        !allowed(GenerateCardsSpec{{{kStrike, false}}}) &&
        !allowed(GenerateCardsSpec{{{kGaze, true}}}) &&
        !allowed(GenerateCardsSpec{{{kGaze, false}, {kStrike, false}}}) &&
        !allowed(GenerateCardsSpec{{{kGaze, false}}, 2}) &&
        !allowed(GenerateCardsSpec{{{kGaze, false}}, 1, CardZone::Draw}) &&
        !allowed(CopyCardsSpec{}) && !allowed(TransformSelectedCardsSpec{{kStrike, false}}),
        "抽后发牌不得放开全队、非授权牌、升级、随机、批量、换区、复制或变化");
}

int Stacks(const PlayerView& player, StatusTypeId type = kPetrifyStatus) {
  for (const auto& status : player.combatant.statuses) if (status.type == type) return status.stacks;
  return 0;
}

int Gazes(const std::vector<CardView>& cards) {
  return static_cast<int>(std::count_if(cards.begin(), cards.end(),
      [](const auto& card) { return card.definition == kGaze; }));
}

// 使用正式注册表和战斗命令。长回归提高生命上限，不预置直视、石化或牌堆顺序。
PlayerSetup Hero(PlayerId id, std::vector<RelicDefinitionId> relics, CardDefinitionId filler = kStrike) {
  return {id, kIroncladCharacter, 300, 300, std::vector<DeckEntry>(24, {filler}), std::move(relics)};
}

struct Fight {
  BattleSystem core{BattleContent()};
  BattleFrame frame{};
  ClientSequence sequences[2]{};

  explicit Fight(std::vector<PlayerSetup> players) {
    const auto* boss = BossDefinition(StageBoss::Taotie, players.size());
    Check(boss != nullptr, "缺少战斗目标");
    auto start = core.start({BattleId{1}, 42, std::move(players), {boss->id}});
    Check(!start.error && !start.update.stopped && start.update.frame, "蛇瞳装配或首轮生成失败");
    frame = std::move(*start.update.frame);
  }

  const PlayerView& Seat(std::size_t seat = 0) const { return frame.snapshot.players.at(seat); }
  int Drawn(std::size_t seat = 0) const {
    int count = 0;
    for (const auto& event : frame.events) {
      const auto* drawn = std::get_if<CardDrawnEvent>(&event.data);
      if (drawn && drawn->player == Seat(seat).player) ++count;
    }
    return count;
  }
  void Send(std::size_t seat, BattleCommand command) {
    const auto player = Seat(seat).player;
    const auto n = ++sequences[seat];
    auto update = core.submit(player, {frame.snapshot.stamp, player, CommandId{n}, n, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
          update.results[0].state == CommandState::Resolved, "直视或跨轮战斗命令结算失败");
    frame = std::move(*update.frame);
  }
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) Send(i, EndTurnCommand{});
    Check(frame.snapshot.stamp.round == round + 1, "未推进至下一轮");
  }
};

void CheckRounds() {
  // R222 抽到时回 1 能量，借此验证打出直视的抽牌确实经过实抽触发器。
  Fight f({Hero(kA, {}), Hero(kB, {kEye}, CardId(CardPool::Ronin, 222))});
  Check(f.Seat(1).hand.size() == 6 && f.Seat(1).hand.back().definition == kGaze &&
        f.Seat(1).energy == 8 && f.Drawn(1) == 5, "蛇瞳应在五张正常牌后生成，生成不算实抽");
  const auto first = f.Seat(1).hand.back().id;
  for (int round = 1; round <= 4; ++round) {
    if (round != 1) f.Next();
    const auto& owner = f.Seat(1);
    Check(f.Drawn(1) == 5 && !Stacks(owner) && !owner.piles.exhaust &&
          Gazes(owner.hand) == (round == 4 ? 2 : 1) &&
          std::any_of(owner.hand.begin(), owner.hand.end(), [first](const auto& card) { return card.id == first; }),
          "未使用的直视须原实例保留，不石化、不减少正常补牌，第 4 轮再发一张");
  }
  const auto fourth = f.Seat(1).hand.back();
  Check(fourth.definition == kGaze && fourth.id != first && !fourth.upgraded, "第 4 轮直视实例错误");
  f.Send(1, PlayCardCommand{first, {}});
  Check(f.Drawn(1) == 3 && f.Seat(1).energy == 11 && Stacks(f.Seat(1)) == 1 &&
        f.Seat(1).piles.exhaust == 1 && f.Seat(1).hand.size() == 9, "直视未零费实抽三张并消耗");
  int drawn = 0;
  bool petrified = false, exhausted = false;
  for (const auto& event : f.frame.events) {
    if (std::holds_alternative<CardDrawnEvent>(event.data)) ++drawn;
    if (const auto* change = std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kPetrifyStatus && change->target == f.Seat(1).combatant.id) {
        Check(drawn == 3 && !petrified && change->stacks == 1, "须在全部实抽之后施加一次石化");
        petrified = true;
      }
    }
    if (const auto* move = std::get_if<CardMovedEvent>(&event.data)) {
      if (move->card.id == first && move->from == CardZone::Resolving && move->to == CardZone::Exhaust) {
        Check(petrified, "不能在石化之前消耗直视");
        exhausted = true;
      }
    }
  }
  Check(exhausted, "缺少直视原实例的消耗事件");
  f.Next();
  Check(f.Drawn(1) == 4 && Stacks(f.Seat(1)) == 1 && f.Seat(1).hand.size() == 5 &&
        f.Seat(1).hand.front().id == fourth.id, "一层石化只减少一张正常牌，另一张直视仍保留");
  f.Send(1, PlayCardCommand{fourth.id, {}});
  Check(f.Drawn(1) == 3 && Stacks(f.Seat(1)) == 2 && f.Seat(1).piles.exhaust == 2,
        "已有石化不可减少直视的额外抽牌，第二次应叠层");
  for (int round : {6, 7}) {
    f.Next();
    Check(Stacks(f.Seat(1)) == 2 && f.Drawn(1) == 3 && Gazes(f.Seat(1).hand) == (round == 7 ? 1 : 0) &&
          !Stacks(f.Seat()) && f.Drawn() == 5 && !Gazes(f.Seat().hand), "石化衰减、串席或第 7 轮发牌错误");
  }
  Check(f.core.abort(BattleId{1}, BattleStopReason::RoomAborted).stopped == BattleStopReason::RoomAborted,
        "无法关闭本场战斗");
  const auto next = f.core.start({BattleId{2}, 42, {Hero(kB, {kEye})}, {BossDefinition(StageBoss::Taotie, 1)->id}});
  Check(!next.error && !next.update.stopped && next.update.frame, "下一场无法开始");
  const auto& hero = next.update.frame->snapshot.players.front();
  Check(next.update.frame->snapshot.stamp.round == 1 && !Stacks(hero) && hero.hand.size() == 6 &&
        Gazes(hero.hand) == 1 && !hero.piles.exhaust && !hero.piles.discard && hero.piles.draw == 19,
        "新战斗应重新触发蛇瞳，不能继承旧战斗牌或石化");
}

void CheckLimits() {
  auto empty = Hero(kA, {kEye});
  empty.permanentDeck.clear();
  Fight dry({empty});
  Check(!dry.Drawn() && Gazes(dry.Seat().hand) == 1, "两堆空时也应生成直视");
  dry.Send(0, PlayCardCommand{dry.Seat().hand.front().id, {}});
  Check(!dry.Drawn() && Stacks(dry.Seat()) == 1 && dry.Seat().piles.exhaust == 1,
        "没有实抽也必须获得石化并消耗");

  Fight shield({Hero(kA, {kEye, EventBenefitRelic(EventId::Z06, 1, false).value()})});
  Check(Stacks(shield.Seat(), kArtifactStatus) == 1, "未获得人工制品");
  shield.Send(0, PlayCardCommand{shield.Seat().hand.back().id, {}});
  Check(shield.Drawn() == 3 && !Stacks(shield.Seat(), kArtifactStatus) && !Stacks(shield.Seat()) &&
        shield.Seat().piles.exhaust == 1, "人工制品只抵消石化，不能撤销抽牌或消耗");
  shield.Next();
  Check(shield.Drawn() == 5, "已被抵消的石化不应扣牌");

  Fight floor({Hero(kA, {kEye, kBell})});
  for (int round = 1; round <= 17; ++round) {
    if (round > 1) floor.Next();
    const int stacks = (round + 1) / 3;
    Check(Stacks(floor.Seat()) == stacks && floor.Drawn() == (round == 1 ? 4 : std::max(0, 5 - stacks) + 2),
          "石化最多扣光正常牌，不能扣除钟舌的两张额外牌");
    if (round % 3 != 1) continue;
    Check(floor.Seat().hand.front().definition == (stacks >= 5 ? kGaze : kStrike), "正常补牌与蛇瞳顺序错误");
    const auto& hand = floor.Seat().hand;
    const auto gaze = std::find_if(hand.begin(), hand.end(), [](const auto& c) { return c.definition == kGaze; });
    Check(gaze != hand.end(), "正常补牌为零也不能跳过蛇瞳");
    floor.Send(0, PlayCardCommand{gaze->id, {}});
    Check(floor.Drawn() == 3 && Stacks(floor.Seat()) == stacks + 1, "石化封底不应限制叠层或额外抽牌");
  }
}

void CheckRelicOrder() {
  // 让第 4 轮从 4 张保留牌开始，正常抽至 9 张，验证最后一张空位归属。
  constexpr auto filler = CardId(CardPool::Colorless, 46);  // 心神不宁
  for (bool eyeFirst : {true, false}) {
    auto player = Hero(kA, {kEye, kBell}, filler);
    if (!eyeFirst) std::reverse(player.relics.begin(), player.relics.end());
    Fight f({player});
    f.Next();
    f.Next();
    Check(f.Seat().hand.size() == 10 && Gazes(f.Seat().hand) == 1, "满手场景准备失败");
    // 首轮直视夹在两轮填充牌之间，不能按手牌位置盲打。
    for (int i = 0; i < 6; ++i) {
      const auto& hand = f.Seat().hand;
      const auto card = std::find_if(hand.begin(), hand.end(),
          [filler](const auto& c) { return c.definition == filler; });
      Check(card != hand.end(), "缺少用于腾空手牌的心神不宁");
      f.Send(0, PlayCardCommand{card->id, {}});
    }
    Check(f.Seat().hand.size() == 4 && Gazes(f.Seat().hand) == 1 && !Stacks(f.Seat()),
          "第 4 轮前应保留旧直视与三张填充牌，且没有石化");
    f.Next();
    Check(f.Seat().hand.size() == 10 && f.Drawn() == (eyeFirst ? 5 : 6) &&
          Gazes(f.Seat().hand) == (eyeFirst ? 2 : 1) &&
          Gazes(f.core.pileCards(kA, CardZone::Discard)) == (eyeFirst ? 0 : 1),
          eyeFirst ? "蛇瞳先结算应占最后一格，钟舌不能额外实抽"
                   : "钟舌先结算应实抽一张，蛇瞳生成的直视进弃牌堆");
    if (!eyeFirst) continue;
    f.Send(0, PlayCardCommand{f.Seat().hand.back().id, {}});
    Check(f.Drawn() == 1 && f.Seat().hand.size() == 10 && Stacks(f.Seat()) == 1 &&
          f.Seat().piles.exhaust == 1, "满手打直视只补空位，仍应获得石化并消耗");
  }
}
}  // namespace

int main() {
  try {
    CheckGenerationGate();
    CheckRounds();
    CheckLimits();
    CheckRelicOrder();
    std::cout << "Gaze tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
