#include <algorithm>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/RelicRegistry.h"
#include "Core/Contracts/BattleSystem.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kA{1}, kB{2};
constexpr auto I(int number) { return CardId(CardPool::Ironclad, number); }
constexpr auto C(int number) { return CardId(CardPool::Colorless, number); }
constexpr auto S(int number) { return CardId(CardPool::Special, number); }
constexpr RelicDefinitionId kLantern{4001}, kTag{4002}, kCrystal{4003},
    kNeedle{4004};
constexpr RelicDefinitionId kGear{4005}, kBrace{4007}, kAsh{4009};
constexpr auto kStrike = I(1), kDefend = I(2), kDoubleStrike = I(113),
               kMetal = S(4), kBurn = S(5);

void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

// 用正式战斗遗物、牌、药水注册表，仅固定基础抽牌量和敌人策略。
struct Registry final : ContentRegistry, IEnemyPolicy {
  CharacterDefinition hero{kIroncladCharacter, 100, 10, 5,
                           {{kStrike, false}}, {}};
  EnemyDefinition enemy{EnemyDefinitionId{6000}, 500, EnemyPolicyId{6000}, {}};
  int attack = 0;

  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return BattleContent().findCard(id);
  }
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return BattleContent().findRelic(id);
  }
  const IContentRule* findRule(ContentRuleId id) const override {
    return BattleContent().findRule(id);
  }
  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return BattleContent().findPotion(id);
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    EnemyPlan action{1, EnemyTargetPolicy::Fixed, {}, {}};
    if (attack)
      action.effects.emplace_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, DealDamageSpec{attack}});
    return action;
  }
};

struct Fight {
  Registry registry;
  BattleSystem core{registry};
  BattleFrame frame{};
  std::map<PlayerId, ClientSequence> sequences;

  static PlayerSetup Player(PlayerId id, std::vector<DeckEntry> deck,
                            std::vector<RelicDefinitionId> relics = {}) {
    return {id,  kIroncladCharacter, 100,
            100, std::move(deck),    std::move(relics)};
  }
  void Start(std::vector<PlayerSetup> players, std::size_t enemies = 1) {
    auto start = core.start(
        {BattleId{1}, 2026, std::move(players),
         std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "event relic battle could not start");
    frame = std::move(*start.update.frame);
  }
  const PlayerView& Seat(PlayerId id = kA) const {
    return frame.snapshot.players.at(id == kA ? 0 : 1);
  }
  CardView Hand(CardDefinitionId def, PlayerId id = kA) const {
    for (const auto& card : Seat(id).hand)
      if (card.definition == def) return card;
    throw std::runtime_error("missing test card " +
                             std::to_string(static_cast<unsigned>(def)));
  }
  const CombatantView& Enemy(std::size_t i = 0) const {
    return frame.snapshot.enemies.at(i).combatant;
  }
  unsigned Draws() const {
    return static_cast<unsigned>(std::count_if(
        frame.events.begin(), frame.events.end(), [](const auto& event) {
          return std::holds_alternative<CardDrawnEvent>(event.data);
        }));
  }
  void Send(BattleCommand command,
            CommandState expected = CommandState::Resolved, PlayerId id = kA) {
    const auto seq = ++sequences[id];
    auto result = core.submit(id, {frame.snapshot.stamp, id, CommandId{seq},
                                   seq, std::move(command)});
    Check(!result.stopped && !result.results.empty() &&
              result.results.front().state == expected,
          "unexpected command receipt at round " +
              std::to_string(frame.snapshot.stamp.round) + ", sequence " +
              std::to_string(seq));
    if (expected != CommandState::Rejected) {
      Check(result.frame.has_value(), "missing authoritative frame");
      frame = std::move(*result.frame);
    }
  }
  void Play(CardDefinitionId def, bool attack = false,
            CommandState result = CommandState::Resolved, PlayerId id = kA) {
    Send(PlayCardCommand{Hand(def, id).id,
                         attack ? std::vector<EntityId>{Enemy().id}
                                : std::vector<EntityId>{}},
         result, id);
  }
  void End(CommandState expected = CommandState::Resolved) {
    if (frame.snapshot.players.size() == 2)
      Send(EndTurnCommand{}, CommandState::Resolved, kB);
    Send(EndTurnCommand{}, expected);
  }
  const ChoiceView& Choice(TargetDomain domain) const {
    const auto& choice = frame.snapshot.pendingChoice;
    Check(choice && choice->owner == kA && choice->rule.domain == domain &&
              choice->rule.minCount == 0 && choice->rule.maxCount >= 1,
          "wrong optional relic choice");
    return *choice;
  }
  void Choose(TargetDomain domain, std::vector<CardInstanceId> cards = {},
              CommandState expected = CommandState::Resolved) {
    Send(ChooseCardsCommand{Choice(domain).request, std::move(cards)},
         expected);
  }
  void Potion(PotionId id, CommandState expected = CommandState::Resolved) {
    Send(UsePotionCommand{PotionDefinitionId{static_cast<std::uint32_t>(id)},
                          {}},
         expected);
  }
};

void RegistryAndLantern() {
  for (const auto id :
       {kLantern, kTag, kCrystal, kNeedle, kGear, kBrace, kAsh}) {
    const auto* entry = LookupRelic(id);
    Check(entry && entry->support == RelicSupport::Battle &&
              entry->family == RelicFamily::Event &&
              BattleContent().findRelic(id),
          "event relic not published as formal battle content");
  }

  Fight normal;
  normal.registry.hero.drawPerTurn = 2;
  normal.Start({Fight::Player(kA, {{kDefend}, {kDefend}}, {kLantern})});
  Check(!normal.frame.snapshot.pendingChoice, "initial deck shuffle used ER01");
  normal.End(CommandState::WaitingForInput);
  const auto first =
      normal.Choice(TargetDomain::OwnDraw).cardOptions.front().id;
  Check(normal.Choice(TargetDomain::OwnDraw).cardOptions.size() == 2,
        "ER01 did not show the recycled instances");
  normal.Choose(TargetDomain::OwnDraw, {CardInstanceId{999}},
                CommandState::Rejected);
  normal.Choose(TargetDomain::OwnDraw, {first});
  Check(normal.frame.snapshot.stamp.round == 2 &&
            normal.Seat().hand.size() == 2 && normal.Draws() == 1 &&
            normal.Seat().hand.front().id == first,
        "ER01 retrieval counted as a draw or lost its round continuation");
  normal.End();
  Check(!normal.frame.snapshot.pendingChoice, "ER01 triggered a second time");

  // C021 将弃牌洗入非空抽牌堆，原有抽牌堆中的牌不能入选。
  Fight explicitShuffle;
  explicitShuffle.registry.hero.drawPerTurn = 4;
  explicitShuffle.Start({Fight::Player(
      kA, {{C(21)}, {C(21)}, {C(21)}, {kDefend}, {kDefend}}, {kLantern})});
  const auto removed = explicitShuffle.Hand(kDefend).id;
  explicitShuffle.Play(kDefend);
  explicitShuffle.Play(C(21), false, CommandState::WaitingForInput);
  const auto& candidates =
      explicitShuffle.Choice(TargetDomain::OwnDraw).cardOptions;
  Check(candidates.size() == 1 && candidates.front().id == removed &&
            explicitShuffle.Seat().piles.draw == 2,
        "ER01 exposed a card that was already in the draw pile");
  explicitShuffle.Choose(TargetDomain::OwnDraw);
  Check(explicitShuffle.Draws() == 1,
        "skipping ER01 must resume the original draw");
  explicitShuffle.Play(C(21));

  Fight simultaneous;
  simultaneous.registry.hero.drawPerTurn = 4;
  simultaneous.Start({Fight::Player(
      kA, {{C(50)}, {C(21)}, {kDefend}, {kDefend}}, {kLantern})});
  simultaneous.Play(C(50));
  simultaneous.Play(kDefend);
  simultaneous.Play(kDefend);
  simultaneous.Play(C(21), false, CommandState::WaitingForInput);
  const auto search = simultaneous.frame.snapshot.pendingChoice.value();
  Check(search.rule.minCount == 1 && search.cardOptions.size() == 2,
        "C050 must get first access to the actual recycled cards");
  const auto retrieved = search.cardOptions.front().id;
  simultaneous.Send(ChooseCardsCommand{search.request, {retrieved}});
  const auto& remaining =
      simultaneous.Choice(TargetDomain::OwnDraw).cardOptions;
  Check(remaining.size() == 1 && remaining.front().id != retrieved,
        "ER01 offered an instance already retrieved by C050");
  simultaneous.Choose(TargetDomain::OwnDraw, {remaining.front().id});
  Check(simultaneous.Seat().hand.size() == 2 && simultaneous.Draws() == 0,
        "C050 and ER01 should both retrieve without counting a draw");
}

void TagAndBrace() {
  Fight tag;
  tag.registry.hero.drawPerTurn = 8;
  tag.Start({Fight::Player(kA,
                           {{kDefend},
                            {kDefend, true},
                            {kDefend},
                            {kStrike, true},
                            {C(52)},
                            {C(53)}},
                           {kTag}),
             Fight::Player(kB, {{kStrike}, {kDefend}})});
  tag.Play(kStrike, true, CommandState::Resolved, kB);
  tag.Play(C(53), true);  // 究极打击不授权交班。
  const auto before = tag.Hand(kDefend).upgraded ? 8 : 5;
  tag.Play(kDefend);
  Check(tag.Seat().combatant.block == before,
        "nonstarter or teammate Strike charged ER02");
  tag.Play(kStrike, true);
  tag.Play(C(52));
  Check(tag.Seat().combatant.block == before + 11,
        "nonstarter Defend consumed ER02");
  const auto second = tag.Hand(kDefend).upgraded ? 8 : 5;
  tag.Play(kDefend);
  Check(tag.Seat().combatant.block == before + 11 + second + 6,
        "ER02 did not add 6 on basic Defend");
  const auto third = tag.Hand(kDefend).upgraded ? 8 : 5;
  tag.Play(kDefend);
  tag.Play(kDefend, false, CommandState::Resolved, kB);
  Check(tag.Seat().combatant.block == before + 11 + second + 6 + third &&
            tag.Seat(kB).combatant.block == 5,
        "ER02 was not spent once per owner per battle");

  Fight brace;
  brace.registry.hero.baseEnergy = 2;
  brace.registry.hero.drawPerTurn = 2;
  brace.Start({Fight::Player(kA, {{C(54)}, {C(54)}}, {kBrace})});
  brace.End();  // 仅回合推进不能消耗资格。
  brace.Play(C(54));
  Check(brace.Seat().energy == 0 && brace.Seat().combatant.block == 10,
        "actual X payment failed to trigger ER07");
  brace.Play(C(54));
  Check(brace.Seat().combatant.block == 10, "zero payment retriggered ER07");
  brace.End();
  brace.Play(C(54));
  Check(brace.Seat().combatant.block == 0, "ER07 reset at round start");
}

void CrystalAndGear() {
  Fight crystal;
  crystal.registry.hero.drawPerTurn = 3;
  crystal.registry.attack = 5;
  crystal.Start(
      {Fight::Player(kA, {{kDefend}, {kDoubleStrike}, {I(3)}}, {kCrystal})});
  crystal.Play(kDefend);
  crystal.End();
  const auto hp = crystal.Enemy().hp;
  crystal.Potion(PotionId::SoldiersStew);
  crystal.Play(kDoubleStrike, true);
  Check(hp - crystal.Enemy().hp == 28,
        "ER03 buff was not limited to the first segment of the next execution");
  crystal.Play(kDefend);
  crystal.End();
  const auto after = crystal.Enemy().hp;
  crystal.Play(I(3), true);
  Check(after - crystal.Enemy().hp == 8,
        "second full block incorrectly rearmed ER03");

  Fight custom;
  custom.registry.hero.drawPerTurn = 3;
  custom.registry.attack = 5;
  custom.Start(
      {Fight::Player(kA, {{kDefend}, {I(118)}, {I(108)}}, {kCrystal})});
  custom.Play(kDefend);
  custom.End();
  custom.Play(I(118), true);  // 挑衅先施加易伤，但不是攻击牌。
  custom.Play(I(108), true);
  Check(custom.Enemy().hp == 480,
        "ER03 did not add a flat 8 to the card rule's already modified damage");

  Fight gear;
  gear.Start({Fight::Player(
      kA, {{I(111)}, {C(53)}, {kDoubleStrike}, {kDoubleStrike}}, {kGear})});
  gear.Play(I(111));
  gear.Potion(PotionId::SoldiersStew);
  gear.Play(C(53), true);
  Check(gear.Seat().combatant.block == 0,
        "ER05 merged repeated executions or accepted three hits");
  gear.Play(kDoubleStrike, true);
  gear.Play(kDoubleStrike, true);
  Check(gear.Seat().combatant.block == 5,
        "ER05 did not reward exactly one two-hit execution");
  gear.End();
  gear.Play(kDoubleStrike, true);
  Check(gear.Seat().combatant.block == 5,
        "ER05 did not reset next player round");

  Fight skipped;
  skipped.registry.enemy.maxHp = 5;
  skipped.Start({Fight::Player(kA, {{kDoubleStrike}}, {kGear})}, 2);
  skipped.Play(kDoubleStrike, true);
  Check(skipped.Enemy().hp == 0 && skipped.Enemy(1).hp == 5 &&
            skipped.Seat().combatant.block == 0,
        "ER05 counted a segment skipped after its target died");
}

void IndependentEventBenefits() {
  const auto inn = EventBenefitRelic(EventId::T11, 1, false).value();
  const auto delay = EventBenefitRelic(EventId::Z07, 1, false).value();
  const auto replay = EventBenefitRelic(EventId::D06, 1, false).value();

  Fight shuffle;
  shuffle.registry.hero.drawPerTurn = 5;
  shuffle.Start(
      {Fight::Player(kA, {{C(21)}, {kDefend}, {kDefend}, {kDefend}, {kDefend}},
                     {kLantern, inn})});
  for (int i = 0; i < 4; ++i) shuffle.Play(kDefend);
  shuffle.Play(C(21), false, CommandState::WaitingForInput);
  const auto moved =
      shuffle.Choice(TargetDomain::OwnDraw).cardOptions.front().id;
  const auto earlyDraws = shuffle.Draws();
  Check(shuffle.Choice(TargetDomain::OwnDraw).cardOptions.size() + earlyDraws ==
            4,
        "ER01 candidates must exclude any card T11 already drew");
  shuffle.Choose(TargetDomain::OwnDraw, {moved});
  Check(shuffle.Seat().hand.size() == 4 && earlyDraws + shuffle.Draws() == 3,
        "T11 and ER01 did not each get their first actual reshuffle trigger");

  Fight payment;
  payment.registry.hero.baseEnergy = 2;
  payment.Start({Fight::Player(kA, {{I(3)}, {I(3)}}, {kBrace, delay})});
  payment.Play(I(3), true);
  Check(payment.Seat().energy == 2 && payment.Seat().combatant.block == 10,
        "ER07 missed the zero balance before Z07 returned the same payment");
  payment.Play(I(3), true);
  Check(payment.Seat().energy == 0 && payment.Seat().combatant.block == 10,
        "Z07 or ER07 improperly reused the first payment trigger");

  Fight copies;
  copies.Start(
      {Fight::Player(kA, {{kDoubleStrike}, {kDoubleStrike}}, {kGear, replay})});
  copies.Play(kDoubleStrike, true);
  Check(copies.Enemy().hp == 480 && copies.Seat().combatant.block == 5,
        "ER05 merged, double-counted, or disabled the D06 replay executions");
  copies.Play(kDoubleStrike, true);
  Check(copies.Enemy().hp == 470 && copies.Seat().combatant.block == 5,
        "D06 or ER05 improperly reused the first attack trigger");
}

void NeedleAndAsh() {
  Fight needle;
  needle.registry.hero.drawPerTurn = 2;
  needle.Start({Fight::Player(kA, {{I(3)}, {I(3)}}, {kNeedle})});
  needle.End();
  const auto chosen = needle.Hand(I(3)).id;
  needle.End(CommandState::WaitingForInput);
  Check(needle.Choice(TargetDomain::OwnHand).cardOptions.size() == 2,
        "ER04 did not offer round-2 hand");
  needle.Choose(TargetDomain::OwnHand, {chosen});
  Check(needle.frame.snapshot.stamp.round == 3 && needle.Draws() == 1 &&
            needle.Seat().hand.size() == 2 &&
            needle.Seat().hand.front().id == chosen &&
            needle.Seat().hand.front().energyCost == 0 &&
            needle.Seat().hand.back().energyCost == 2,
        "ER04 did not retain and discount the exact chosen instance");
  needle.End();
  Check(needle.frame.snapshot.stamp.round == 4 &&
            needle.Hand(I(3)).energyCost == 2,
        "ER04 leaked its third-round reduction");

  Fight x;
  x.registry.hero.drawPerTurn = 1;
  x.Start({Fight::Player(kA, {{C(54)}}, {kNeedle})});
  x.End();
  const auto xId = x.Hand(C(54)).id;
  x.End(CommandState::WaitingForInput);
  x.Choose(TargetDomain::OwnHand, {xId});
  Check(x.Hand(C(54)).id == xId && x.Hand(C(54)).energyCost == 10 &&
            x.Draws() == 0,
        "ER04 failed to retain the X card without discounting its quote");

  Fight ash;
  ash.registry.hero.drawPerTurn = 4;
  // 使用不带虚无的灼烧，确保未处理的状态牌下轮仍可用。
  ash.Start(
      {Fight::Player(kA, {{kDefend}, {kBurn}, {kBurn}, {kBurn}}, {kAsh})});
  ash.Potion(PotionId::Ashwater, CommandState::WaitingForInput);
  ash.Choose(TargetDomain::OwnHand, {ash.Hand(kDefend).id});
  Check(ash.Seat().combatant.block == 0,
        "ordinary exhausted card charged ER09");
  ash.Potion(PotionId::Ashwater, CommandState::WaitingForInput);
  const auto& hand = ash.Seat().hand;
  ash.Choose(TargetDomain::OwnHand, {hand[0].id, hand[1].id});
  Check(ash.Seat().combatant.block == 6 && ash.Seat().piles.exhaust == 3,
        "active potion exhaust must award ER09 only once for a batch");
  const auto untouched = ash.Hand(kBurn).id;
  ash.End();
  Check(ash.Hand(kBurn).id == untouched,
        "untouched Burn must recycle for the second-round exhaust");
  ash.Potion(PotionId::Ashwater, CommandState::WaitingForInput);
  ash.Choose(TargetDomain::OwnHand, {untouched});
  Check(ash.Seat().combatant.block == 6,
        "ER09 did not reset next player round");

  Fight activeSkill;
  activeSkill.Start({Fight::Player(kA, {{I(308)}, {kMetal}, {S(6)}}, {kAsh})});
  activeSkill.Play(I(308), false, CommandState::WaitingForInput);
  const auto skillChoice = activeSkill.frame.snapshot.pendingChoice.value();
  activeSkill.Send(
      ChooseCardsCommand{skillChoice.request, {activeSkill.Hand(kMetal).id}});
  Check(activeSkill.Seat().combatant.block == 6,
        "skill-driven active exhaust did not award ER09");
  activeSkill.Play(S(6));
  Check(activeSkill.Seat().combatant.block == 6 &&
            activeSkill.Seat().piles.exhaust == 2,
        "playing a status card into exhaust reused ER09 in the same round");

  Fight ethereal;
  ethereal.registry.attack = 10;
  ethereal.Start({Fight::Player(kA, {{kMetal}}, {kAsh})});
  ethereal.End();
  Check(
      ethereal.Seat().piles.exhaust == 1 && ethereal.Seat().combatant.hp == 83,
      "Molten Metal must deal 2 damage, amplify the enemy hit to 15, and exhaust without awarding ER09");
}
}  // namespace

int main() {
  try {
    RegistryAndLantern();
    TagAndBrace();
    CrystalAndGear();
    IndependentEventBenefits();
    NeedleAndAsh();
    std::cout << "Event relic tests passed\n";
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << ex.what() << '\n';
    return 1;
  }
}
