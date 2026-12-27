#ifndef COCOSTHESPIRE_CLASSES_CONTENT_TESTS_CARDFIGHT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_TESTS_CARDFIGHT_H_

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/DrawSystem.h"
#include "Content/CardDescriptions.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"
#include "Model/PlayerState.h"

namespace cts::content::card_test {
using namespace cts::battle;
using namespace cts::content;
using Deck = std::vector<DeckEntry>;
constexpr PlayerId kPlayer{1};
constexpr std::uint64_t kSeed = 578;
constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}
constexpr auto kBlade = CardId(CardPool::Special, 2);

inline void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}
inline int Stacks(const CombatantView& target, StatusTypeId id) {
  for (const auto& status : target.statuses)
    if (status.type == id) return status.stacks;
  return 0;
}
inline bool Has(const std::vector<CardView>& cards, CardInstanceId id) {
  return std::any_of(cards.begin(), cards.end(),
                     [id](const auto& card) { return card.id == id; });
}

// 只替换角色、敌人和意图；两种形态、选择、归堆、重放及触发均由正式战斗入口处理。
struct Registry : CardRegistry, IEnemyPolicy {
  CharacterDefinition hero{CharacterDefinitionId{1}, 100, 10, 1, {}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{1}, 500, EnemyPolicyId{1}, {}};
  std::vector<EffectSpec> actions;

  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    return {1, EnemyTargetPolicy::Fixed, {}, actions};
  }
};

// 借同一洗牌函数排好入场清单，不跳过开局洗牌和固有排序，不修改已开场的状态。
inline Deck OrderedDeck(Deck order, const Deck& rest) {
  order.insert(order.end(), rest.begin(), rest.end());
  PlayerState probe;
  for (std::size_t i = 0; i < order.size(); ++i) {
    probe.piles.draw.push_back(static_cast<CardInstanceId>(i));
  }
  DrawSystem::SeedShuffleRandom(probe, kSeed, 0);
  DrawSystem::ShuffleInitialDeck(probe);
  Deck deck(order.size());
  auto top = probe.piles.draw.rbegin();
  for (const auto& entry : order)
    deck[static_cast<std::size_t>(*top++)] = entry;
  return deck;
}

struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame{};
  ClientSequence sequence = 0;

  Fight(const Deck& hand, const Deck& rest = {}, int energy = 10,
        std::size_t enemies = 1, std::vector<EffectSpec> actions = {},
        int enemyHp = 500, int hp = 100, int secondPhaseHp = 0,
        MonsterMechanic monster = MonsterMechanic::None) {
    if (secondPhaseHp) registry.enemy.secondPhaseHp = secondPhaseHp;
    registry.enemy.monster = monster;
    registry.hero.baseEnergy = energy;
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    registry.enemy.maxHp = enemyHp;
    registry.actions = std::move(actions);
    auto start = battle.start(
        {BattleId{1},
         kSeed,
         {{kPlayer, registry.hero.id, hp, 100, OrderedDeck(hand, rest), {}}},
         std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "战斗装配失败，首牌：" +
              std::string(FindCardInfo(hand.front().definition)->name));
    frame = std::move(*start.update.frame);
    Check(Player().hand.size() == hand.size(), "首轮抽牌数错误");
  }
  const PlayerView& Player() const { return frame.snapshot.players.at(0); }
  const CombatantView& Hero() const { return Player().combatant; }
  const CombatantView& Enemy(std::size_t index = 0) const {
    return frame.snapshot.enemies.at(index).combatant;
  }
  CardView Card(CardDefinitionId id) const {
    for (const auto& card : Player().hand)
      if (card.definition == id) return card;
    throw std::runtime_error("手里缺少：" +
                             std::string(FindCardInfo(id)->name));
  }
  int Damage(std::size_t index = 0) const {
    return Enemy(index).maxHp - Enemy(index).hp;
  }
  int Hits() const {
    int hits = 0;
    for (const auto& event : frame.events) {
      const auto* d = std::get_if<DamageAppliedEvent>(&event.data);
      if (d && d->kind == DamageKind::Attack && d->source == Hero().id) ++hits;
    }
    return hits;
  }
  void Submit(BattleCommand command, const std::string& action,
              CommandState expected = CommandState::Resolved) {
    ++sequence;
    auto update = battle.submit(
        kPlayer, {frame.snapshot.stamp, kPlayer, CommandId{sequence}, sequence,
                  std::move(command)});
    Check(!update.stopped && !update.results.empty() &&
              update.results.front().state == expected,
          action + "：战斗命令回执错误");
    if (expected == CommandState::Rejected) {
      Check(update.results.front().error == CommandError::InvalidTarget &&
                !update.frame,
            action + "：非法目标应被无损拒绝");
      return;
    }
    Check(update.frame.has_value(), action + "：没有战斗帧");
    frame = std::move(*update.frame);
  }
  void Play(CardDefinitionId id, int target = -1, bool wait = false) {
    const auto card = Card(id);
    const auto& info = *FindCardInfo(id);
    const auto label = std::string(info.name) + (card.upgraded ? "+" : "");
    PlayCardCommand cmd{card.id, {}};
    if (target >= 0)
      cmd.targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Submit(cmd, label,
           wait ? CommandState::WaitingForInput : CommandState::Resolved);
    Check(frame.snapshot.pendingChoice.has_value() == wait,
          label + "：选择时机错误");
    if (info.kind == CardKind::Power) {
      for (auto zone : {CardZone::Hand, CardZone::Draw, CardZone::Discard,
                        CardZone::Exhaust}) {
        Check(!Has(battle.pileCards(kPlayer, zone), card.id),
              label + "：能力牌应直接离场");
      }
    }
  }
  void Choose(CardInstanceId id) {
    const auto& choice = frame.snapshot.pendingChoice.value();
    Check(choice.rule.domain == TargetDomain::OwnHand &&
              choice.rule.minCount == 1 && choice.rule.maxCount == 1 &&
              Has(choice.cardOptions, id),
          "选牌范围错误");
    Submit(ChooseCardsCommand{choice.request, {id}}, "选牌");
    Check(!frame.snapshot.pendingChoice, "不应出现第二次选择");
  }
  void Next() {
    const auto before = frame.snapshot.stamp.round;
    Submit(EndTurnCommand{}, "结束回合");
    Check(frame.snapshot.outcome || frame.snapshot.stamp.round == before + 1,
          "未推进到下一轮");
  }
};

}  // namespace cts::content::card_test
#endif
