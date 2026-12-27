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
constexpr auto kTemptation = CardId(CardPool::Special, 6);
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kPurify = CardId(CardPool::Colorless, 10);
constexpr auto kMaster = CardId(CardPool::Colorless, 12);
constexpr auto kStrike = CardId(CardPool::Ironclad, 1);
constexpr auto kEye = BossRelicId(StageBoss::Medusa, 1);
constexpr auto kBell = BossRelicId(StageBoss::Giant, 2);
constexpr PlayerId kA{1}, kB{2};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void CheckGenerationGate() {
  const auto* card = FindCardInfo(kTemptation);
  const auto* def = BattleContent().findCard(kTemptation);
  Check(card && card->name == "诱惑" && card->kind == CardKind::Status &&
            card->rarity == Rarity::Special && !card->IsCharacterReward(true) &&
            !card->IsCharacterReward(false) &&
            !NextCardUpgrade({kTemptation}) &&
            TransformCandidates(kTemptation, false).empty() &&
            TransformCandidates(kTemptation, true).empty(),
        "诱惑不是永久奖励、升级或变化目标");
  Check(def && !def->upgraded && def->base.cardClass == CardClass::Other &&
            !def->base.unplayable && def->base.retain && !def->base.ethereal &&
            def->base.exhaustOnPlay && def->base.energyCost == 0 &&
            def->base.battleOnly && def->base.afterDrawGeneration,
        "诱惑应是零费、可打出、保留、消耗且仅限战斗的状态牌，无虚无");

  const auto allowed = [](PrimitiveEffect effect, HookPoint point,
                          TargetBinding target = TargetBinding::Actor) {
    auto result = RuntimeEffectSystem::Resolve(
        {PrimitiveEffectSpec{target, std::move(effect)}}, EntityId{1}, {},
        &BattleContent(), point);
    return !std::holds_alternative<ActionFault>(result);
  };
  for (auto hook : {HookPoint::BattleStarted, HookPoint::TurnStarting,
                    HookPoint::AfterNormalDraw, HookPoint::CardResolved,
                    HookPoint::TurnEnding}) {
    for (auto id : {kTemptation, kCoin, kPurify, kMaster, kStrike}) {
      for (bool upgraded : {false, true}) {
        const bool expected =
            (hook == HookPoint::AfterNormalDraw && !upgraded &&
             (id == kTemptation || id == kCoin)) ||
            (hook == HookPoint::BattleStarted &&
             ((id == kPurify && upgraded) || (id == kMaster && !upgraded)));
        Check(
            allowed(GenerateCardsSpec{{{id, upgraded}}}, hook) == expected,
            "钩子只可向本人生成获准的确切牌面：抽后诱惑/金币，开战净化+/战略大师");
      }
    }
  }
  // 两个获准钩子都不得把单张定向发牌授权扩大为通用牌区修改。
  for (const auto point :
       {HookPoint::AfterNormalDraw, HookPoint::BattleStarted}) {
    const CardGenerationEntry entry =
        point == HookPoint::AfterNormalDraw
            ? CardGenerationEntry{kTemptation, false}
            : CardGenerationEntry{kPurify, true};
    const CardGenerationEntry other = point == HookPoint::AfterNormalDraw
                                          ? CardGenerationEntry{kCoin, false}
                                          : CardGenerationEntry{kMaster, false};
    Check(!allowed(GenerateCardsSpec{{entry}}, point,
                   TargetBinding::AllLivingPlayers) &&
              !allowed(GenerateCardsSpec{{entry, other}}, point) &&
              !allowed(GenerateCardsSpec{{entry}, 2}, point) &&
              !allowed(GenerateCardsSpec{{entry}, 1, CardZone::Draw}, point) &&
              !allowed(GenerateCardsSpec{{entry}, 1, CardZone::Hand, true},
                       point) &&
              !allowed(CopyCardsSpec{}, point) &&
              !allowed(TransformSelectedCardsSpec{{kStrike, false}}, point),
          "发牌不得放开全队、随机、批量、换区、复制或变化");
  }
}

int Stacks(const PlayerView& player, StatusTypeId type = kPetrifyStatus) {
  for (const auto& status : player.combatant.statuses)
    if (status.type == type) return status.stacks;
  return 0;
}

int Temptations(const std::vector<CardView>& cards) {
  return static_cast<int>(std::count_if(
      cards.begin(), cards.end(),
      [](const auto& card) { return card.definition == kTemptation; }));
}

bool HasCard(const std::vector<CardView>& cards, CardInstanceId id) {
  return std::any_of(cards.begin(), cards.end(),
                     [id](const auto& card) { return card.id == id; });
}

// 使用正式注册表和战斗命令。长回归提高生命上限，不预置诱惑、石化或牌堆顺序。
PlayerSetup Hero(PlayerId id, std::vector<RelicDefinitionId> relics,
                 CardDefinitionId filler = kStrike) {
  return {id,
          kIroncladCharacter,
          500,
          500,
          std::vector<DeckEntry>(24, {filler}),
          std::move(relics)};
}

struct Fight {
  BattleSystem core{BattleContent()};
  BattleFrame frame{};
  ClientSequence sequences[2]{};

  explicit Fight(std::vector<PlayerSetup> players) {
    const auto lineup = BossLineup(StageBoss::Taotie, players.size());
    Check(!lineup.empty(), "缺少战斗目标");
    auto start = core.start({BattleId{1}, 42, std::move(players), lineup});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "蛇瞳装配或首轮生成失败");
    frame = std::move(*start.update.frame);
  }

  const PlayerView& Seat(std::size_t seat = 0) const {
    return frame.snapshot.players.at(seat);
  }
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
    auto update = core.submit(player, {frame.snapshot.stamp, player,
                                       CommandId{n}, n, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
              update.results[0].state == CommandState::Resolved,
          "诱惑或跨轮战斗命令结算失败");
    frame = std::move(*update.frame);
  }
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i)
      Send(i, EndTurnCommand{});
    Check(frame.snapshot.stamp.round == round + 1, "未推进至下一轮");
  }
};

void CheckRounds() {
  // R222 抽到时回 1 能量，借此验证诱惑确实经过实抽触发器。加长牌堆隔离洗回与新发牌。
  constexpr auto rhythm = CardId(CardPool::Ronin, 222);
  auto player = Hero(kB, {kEye}, rhythm);
  player.permanentDeck.resize(48, {rhythm});
  Fight f({Hero(kA, {}), std::move(player)});
  Check(f.Seat(1).hand.size() == 6 &&
            f.Seat(1).hand.back().definition == kTemptation &&
            !f.Seat(1).hand.back().upgraded && f.Seat(1).energy == 8 &&
            f.Drawn(1) == 5,
        "蛇瞳应在五张正常牌后生成基础诱惑，生成不算实抽");
  const auto first = f.Seat(1).hand.back().id;
  for (int round : {2, 3, 4}) {
    f.Next();
    const auto& owner = f.Seat(1);
    const auto discard = f.core.pileCards(kB, CardZone::Discard);
    Check(f.Drawn(1) == 5 && !Stacks(owner) && !owner.piles.exhaust &&
              Temptations(owner.hand) == (round == 4 ? 2 : 1) &&
              HasCard(owner.hand, first) && !Temptations(discard),
          "未打的诱惑应原实例保留、不石化、不扣正常补牌，第 4 轮再发一张");
  }
  const auto fourth = f.Seat(1).hand.back();
  Check(fourth.definition == kTemptation && fourth.id != first &&
            !fourth.upgraded,
        "第 4 轮诱惑实例错误");
  f.Send(1, PlayCardCommand{fourth.id, {}});
  Check(f.Drawn(1) == 3 && f.Seat(1).energy == 11 && Stacks(f.Seat(1)) == 1 &&
            f.Seat(1).piles.exhaust == 1 && f.Seat(1).hand.size() == 9,
        "诱惑未零费实抽三张并消耗");
  int drawn = 0;
  bool petrified = false, exhausted = false;
  for (const auto& event : f.frame.events) {
    if (std::holds_alternative<CardDrawnEvent>(event.data)) ++drawn;
    if (const auto* change = std::get_if<StatusChangedEvent>(&event.data)) {
      if (change->status == kPetrifyStatus &&
          change->target == f.Seat(1).combatant.id) {
        Check(drawn == 3 && !petrified && change->stacks == 1,
              "须在全部实抽之后施加一次石化");
        petrified = true;
      }
    }
    if (const auto* move = std::get_if<CardMovedEvent>(&event.data)) {
      if (move->card.id == fourth.id && move->from == CardZone::Resolving &&
          move->to == CardZone::Exhaust) {
        Check(petrified && !exhausted, "诱惑须在石化之后消耗一次");
        exhausted = true;
      }
    }
  }
  Check(exhausted, "缺少诱惑原实例的消耗事件");
  for (int round : {5, 6, 7}) {
    f.Next();
    Check(f.Drawn(1) == 4 && Stacks(f.Seat(1)) == 1 &&
              f.Seat(1).piles.exhaust == 1 &&
              f.Seat(1).hand.size() == (round == 7 ? 6 : 5) &&
              Temptations(f.Seat(1).hand) == (round == 7 ? 2 : 1) &&
              HasCard(f.Seat(1).hand, first) && !Stacks(f.Seat()) &&
              f.Drawn() == 5 && !Temptations(f.Seat().hand),
          "一层石化只扣本人一张正常牌，第 7 轮再发一张诱惑");
  }
  const auto seventh = f.Seat(1).hand.back();
  Check(seventh.definition == kTemptation && !seventh.upgraded &&
            seventh.id != fourth.id && seventh.id != first,
        "第 7 轮诱惑应是新的基础实例");
  f.Send(1, PlayCardCommand{seventh.id, {}});
  const auto exhaust = f.core.pileCards(kB, CardZone::Exhaust);
  Check(f.Drawn(1) == 3 && f.Seat(1).energy == 10 && Stacks(f.Seat(1)) == 2 &&
            exhaust.size() == 2 && HasCard(exhaust, fourth.id) &&
            HasCard(exhaust, seventh.id),
        "已有石化不可减少诱惑的额外抽牌，第二次应叠层并消耗原实例");
  for (int round : {8, 9, 10}) {
    f.Next();
    Check(Stacks(f.Seat(1)) == 2 && f.Drawn(1) == 3 &&
              Temptations(f.Seat(1).hand) == (round == 10 ? 2 : 1) &&
              !Stacks(f.Seat()) && f.Drawn() == 5 &&
              !Temptations(f.Seat().hand),
          "石化衰减、串席或第 10 轮发牌错误");
  }
  Check(f.core.abort(BattleId{1}, BattleStopReason::RoomAborted).stopped ==
            BattleStopReason::RoomAborted,
        "无法关闭本场战斗");
  const auto next = f.core.start(
      {BattleId{2}, 42, {Hero(kB, {kEye})}, BossLineup(StageBoss::Taotie, 1)});
  Check(!next.error && !next.update.stopped && next.update.frame,
        "下一场无法开始");
  const auto& hero = next.update.frame->snapshot.players.front();
  Check(next.update.frame->snapshot.stamp.round == 1 && !Stacks(hero) &&
            hero.hand.size() == 6 && Temptations(hero.hand) == 1 &&
            !hero.piles.exhaust && !hero.piles.discard && hero.piles.draw == 19,
        "新战斗应重新触发蛇瞳，不能继承旧战斗牌或石化");
}

void CheckLimits() {
  auto empty = Hero(kA, {kEye});
  empty.permanentDeck.clear();
  Fight dry({empty});
  Check(!dry.Drawn() && Temptations(dry.Seat().hand) == 1,
        "两堆空时也应生成诱惑");
  dry.Send(0, PlayCardCommand{dry.Seat().hand.front().id, {}});
  Check(
      !dry.Drawn() && Stacks(dry.Seat()) == 1 && dry.Seat().piles.exhaust == 1,
      "没有实抽也必须获得石化并消耗");

  Fight recycle({empty});
  const auto original = recycle.Seat().hand.front().id;
  recycle.Next();
  Check(!recycle.Drawn() && recycle.Seat().hand.size() == 1 &&
            HasCard(recycle.Seat().hand, original) &&
            !recycle.Seat().piles.discard && !recycle.Seat().piles.exhaust &&
            !Stacks(recycle.Seat()),
        "即使抽牌堆和弃牌堆都为空，未打的诱惑也必须原实例保留且不算抽牌");

  Fight shield(
      {Hero(kA, {kEye, EventBenefitRelic(EventId::Z06, 1, false).value()})});
  Check(Stacks(shield.Seat(), kArtifactStatus) == 1, "未获得人工制品");
  shield.Send(0, PlayCardCommand{shield.Seat().hand.back().id, {}});
  Check(shield.Drawn() == 3 && !Stacks(shield.Seat(), kArtifactStatus) &&
            !Stacks(shield.Seat()) && shield.Seat().piles.exhaust == 1,
        "人工制品只抵消石化，不能撤销抽牌或消耗");
  shield.Next();
  Check(shield.Drawn() == 5, "已被抵消的石化不应扣牌");

  Fight floor({Hero(kA, {kEye, kBell})});
  for (int round = 1; round <= 17; ++round) {
    if (round > 1) floor.Next();
    const int stacks = (round + 1) / 3;
    Check(Stacks(floor.Seat()) == stacks &&
              floor.Drawn() == (round == 1 ? 4 : std::max(0, 5 - stacks) + 2),
          "石化最多扣光正常牌，不能扣除钟舌的两张额外牌");
    if (round % 3 != 1) continue;
    const auto& hand = floor.Seat().hand;
    Check(!hand.empty() &&
              hand.front().definition == (stacks >= 5 ? kTemptation : kStrike),
          "正常补牌与蛇瞳顺序错误");
    const auto temptation =
        std::find_if(hand.begin(), hand.end(),
                     [](const auto& c) { return c.definition == kTemptation; });
    Check(temptation != hand.end(), "正常补牌为零也不能跳过蛇瞳");
    floor.Send(0, PlayCardCommand{temptation->id, {}});
    Check(floor.Drawn() == 3 && Stacks(floor.Seat()) == stacks + 1,
          "石化封底不应限制叠层或额外抽牌");
  }
}

void CheckRelicOrder() {
  // 让第 4 轮从 4 张保留牌（含首轮诱惑）开始，正常抽至 9 张，验证最后一格归属。
  constexpr auto filler = CardId(CardPool::Colorless, 46);  // 心神不宁
  for (bool eyeFirst : {true, false}) {
    auto player = Hero(kA, {kEye, kBell}, filler);
    if (!eyeFirst) std::reverse(player.relics.begin(), player.relics.end());
    Fight f({player});
    Check(f.Drawn() == 4 && f.Seat().hand.size() == 5 &&
              f.Seat().hand.back().definition == kTemptation,
          "首轮应是四张正常牌加一张诱惑，钟舌不额外抽牌");
    const auto first = f.Seat().hand.back().id;
    f.Next();
    f.Next();
    Check(f.Seat().hand.size() == 10 && Temptations(f.Seat().hand) == 1 &&
              HasCard(f.Seat().hand, first),
          "满手应由九张保留填充牌与首轮诱惑组成");
    for (int i = 0; i < 6; ++i) {
      const auto& hand = f.Seat().hand;
      const auto card =
          std::find_if(hand.begin(), hand.end(),
                       [=](const auto& c) { return c.definition == filler; });
      Check(card != hand.end(), "缺少用于腾空手牌的心神不宁");
      f.Send(0, PlayCardCommand{card->id, {}});
    }
    Check(f.Seat().hand.size() == 4 && Temptations(f.Seat().hand) == 1 &&
              !Stacks(f.Seat()),
          "第 4 轮前应保留三张心神不宁和首轮诱惑，且没有石化");
    f.Next();
    const auto discard = f.core.pileCards(kA, CardZone::Discard);
    Check(f.Seat().hand.size() == 10 && f.Drawn() == (eyeFirst ? 5 : 6) &&
              Temptations(f.Seat().hand) == (eyeFirst ? 2 : 1) &&
              HasCard(f.Seat().hand, first) &&
              Temptations(discard) == (eyeFirst ? 0 : 1),
          eyeFirst
              ? "蛇瞳先结算应占最后一格，钟舌不能额外实抽"
              : "钟舌先结算应实抽一张，新诱惑溢出到弃牌堆，首轮实例仍留手");
    if (!eyeFirst) continue;
    const auto fresh = f.Seat().hand.back();
    Check(
        fresh.definition == kTemptation && fresh.id != first && !fresh.upgraded,
        "末位须为新生成的基础诱惑");
    f.Send(0, PlayCardCommand{fresh.id, {}});
    Check(f.Drawn() == 1 && f.Seat().hand.size() == 10 &&
              Stacks(f.Seat()) == 1 && f.Seat().piles.exhaust == 1 &&
              HasCard(f.core.pileCards(kA, CardZone::Exhaust), fresh.id),
          "满手打诱惑只补空位，仍应获得石化并消耗原实例");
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
