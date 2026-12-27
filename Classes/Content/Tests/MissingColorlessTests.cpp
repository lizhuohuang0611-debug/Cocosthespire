#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/CardTriggers.h"
#include "Battle/Systems/DrawSystem.h"
#include "Content/BattleContent.h"
#include "Content/CardDescriptions.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
#include "Network/OnlineBattleClient.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"
#include "Protocol/Codec.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using Deck = std::vector<DeckEntry>;
constexpr PlayerId kA{1}, kB{2};
constexpr EnemyDefinitionId kEnemy{1}, kOtherEnemy{2};
constexpr auto kWaiting = CommandState::WaitingForInput;
constexpr auto kRejected = CommandState::Rejected;
constexpr auto C(unsigned n) { return CardId(CardPool::Colorless, n); }
constexpr auto I(unsigned n) { return CardId(CardPool::Ironclad, n); }
constexpr auto S(unsigned n) { return CardId(CardPool::Silent, n); }
constexpr auto Special(unsigned n) { return CardId(CardPool::Special, n); }

void Check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct Registry final : CardRegistry, IEnemyPolicy {
  std::array<CharacterDefinition, 2> heroes{
      {{kIroncladCharacter, 100, 15, 10, {}, {}},
       {kSilentCharacter, 100, 15, 10, {}, {}}}};
  EnemyDefinition first{kEnemy, 500, EnemyPolicyId{1}, {}};
  EnemyDefinition second{kOtherEnemy, 500, EnemyPolicyId{1}, {}};
  std::optional<CardDefinition> testCard;
  const CardDefinition* findCard(CardDefinitionId id) const override {
    return testCard && testCard->id == id ? &*testCard
                                          : CardRegistry::findCard(id);
  }
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    for (const auto& hero : heroes)
      if (hero.id == id) return &hero;
    return nullptr;
  }
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return id == first.id ? &first : id == second.id ? &second : nullptr;
  }
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return id == first.policy ? this : nullptr;
  }
  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return BattleContent().findPotion(id);
  }
  EnemyPlan plan(const EnemyDecisionView&, DecisionRandom&) const override {
    return {1, EnemyTargetPolicy::Fixed, {}, {}};
  }
};

struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame;
  std::array<ClientSequence, 2> sequence{};

  void Start(const Deck& a, const Deck& b = {}, std::uint64_t seed = 0,
             bool twoEnemies = false, bool duplicate = false) {
    PlayerSetup setup{kA, kIroncladCharacter, 100, 100, a, {}};
    if (duplicate) {
      setup.potionCapacity = 1;
      setup.potions = {
          static_cast<PotionDefinitionId>(PotionId::DuplicationPotion)};
    }
    BattleSetup configuration{BattleId{1}, seed, {setup}, {kEnemy}};
    if (!b.empty())
      configuration.players.push_back({kB, kSilentCharacter, 100, 100, b, {}});
    if (twoEnemies) configuration.encounter.push_back(kOtherEnemy);
    auto started = battle.start(configuration);
    Check(!started.error && !started.update.stopped &&
              started.update.frame.has_value(),
          "battle setup failed");
    frame = std::move(*started.update.frame);
  }

  const PlayerView& Seat(PlayerId id = kA) const {
    return frame.snapshot.players.at(id == kA ? 0 : 1);
  }
  const ChoiceView& Choice() const {
    return frame.snapshot.pendingChoice.value();
  }
  CardView Find(CardDefinitionId definition, PlayerId owner = kA) const {
    const auto& hand = Seat(owner).hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(),
                     [&](const auto& c) { return c.definition == definition; });
    Check(card != hand.end(), "expected card not in hand");
    return *card;
  }

  void Send(PlayerId p, BattleCommand command,
            CommandState expected = CommandState::Resolved) {
    const auto kind = command.index();
    const auto next = ++sequence.at(p == kA ? 0 : 1);
    auto result = battle.submit(p, {frame.snapshot.stamp, p, CommandId{next},
                                    next, std::move(command)});
    if (result.stopped || result.results.empty() ||
        result.results.front().state != expected) {
      std::cerr << "command=" << kind << " seat=" << static_cast<unsigned>(p)
                << " seq=" << next
                << " expected=" << static_cast<int>(expected);
      if (!result.results.empty())
        std::cerr << " actual="
                  << static_cast<int>(result.results.front().state) << " error="
                  << static_cast<int>(result.results.front().error);
      if (result.stopped)
        std::cerr << " stopped=" << static_cast<int>(*result.stopped);
      std::cerr << '\n';
      throw std::runtime_error("unexpected command result");
    }
    if (expected == kRejected) {
      Check(!result.frame &&
                battle.snapshot().stamp.version == frame.snapshot.stamp.version,
            "rejected command advanced battle");
    } else {
      Check(result.frame.has_value(), "missing battle frame");
      frame = std::move(*result.frame);
    }
  }

  void Play(CardDefinitionId id, PlayerId player = kA,
            CommandState expected = CommandState::Resolved) {
    const auto card = Find(id, player);
    const auto* definition = registry.findCard(id);
    const auto& form = card.upgraded ? *definition->upgraded : definition->base;
    std::vector<EntityId> targets;
    if (form.playTargets.domain == TargetDomain::LivingEnemies)
      targets.push_back(frame.snapshot.enemies.front().combatant.id);
    Send(player, PlayCardCommand{card.id, std::move(targets)}, expected);
  }

  template <typename Event>
  std::size_t Events() const {
    return std::count_if(frame.events.begin(), frame.events.end(),
                         [](const auto& event) {
                           return std::holds_alternative<Event>(event.data);
                         });
  }
};

void Discovery() {
  constexpr TargetRule generated{TargetDomain::GeneratedCards, 1, 1};
  constexpr TargetRule actualPile{TargetDomain::OwnDraw, 1, 1};
  Check(!DescribeCardChoice(C(2), false, 0, &generated).empty() &&
            DescribeCardChoice(C(2), false, 0, &actualPile).empty(),
        "Discovery needs a distinct choice prompt, not a draw-pile prompt");
  Fight game;
  game.Start({{I(2)}}, {{C(2)}, {C(2), true}, {S(1)}});
  const auto base = game.Find(C(2), kB);  // 使用下方实际选定的升级标记。
  const auto stock = game.Seat(kB).piles;
  const auto energy = game.Seat(kB).energy;
  game.Play(C(2), kB, kWaiting);
  const auto choice = game.Choice();
  Check(choice.owner == kB &&
            choice.rule.domain == TargetDomain::GeneratedCards &&
            choice.rule.minCount == 1 && choice.rule.maxCount == 1 &&
            choice.cardOptions.size() == 3,
        "Discovery must open the generated choice domain");
  const auto during = game.Seat(kB).piles;
  Check(during.draw == stock.draw && during.discard == stock.discard &&
            during.exhaust == stock.exhaust && game.Seat(kB).hand.size() == 2 &&
            game.Seat(kB).energy == energy - 1 &&
            !game.Events<CardDrawnEvent>(),
        "Discovery options must not occupy any physical pile or trigger draws");
  std::set<CardDefinitionId> distinct;
  for (const auto& card : choice.cardOptions) {
    const auto* info = FindCardInfo(card.definition);
    Check(
        info && info->pool == CardPool::Silent &&
            info->IsCharacterReward(true) && !card.upgraded &&
            card.energyCost == 0 && distinct.insert(card.definition).second,
        "Discovery candidates must be distinct eligible cards from the actual co-op seat");
  }
  const auto picked = choice.cardOptions.front();
  game.Send(kA, ChooseCardsCommand{choice.request, {picked.id}}, kRejected);
  game.Send(kB, ChooseCardsCommand{choice.request, {base.id}}, kRejected);
  game.Send(kB, ChooseCardsCommand{choice.request, {picked.id, picked.id}},
            kRejected);
  Check(game.Choice().request == choice.request &&
            game.Choice().cardOptions.front().id == picked.id,
        "rejected answer must retain the original options");
  game.Send(kB, ChooseCardsCommand{choice.request, {picked.id}});
  const auto created = game.Find(picked.definition, kB);
  Check(created.id != picked.id && created.energyCost == 0 &&
            !game.Events<CardDrawnEvent>() &&
            game.Seat(kB).piles.exhaust == (base.upgraded ? 0 : 1) &&
            game.Seat(kB).piles.discard == (base.upgraded ? 1 : 0),
        "only the selected definition becomes a new, free, non-drawn instance");
  game.Play(C(2), kB, kWaiting);
  const auto second = game.Choice();
  game.Send(kB, ChooseCardsCommand{choice.request, {picked.id}}, kRejected);
  game.Send(kB, ChooseCardsCommand{second.request, {second.cardOptions[1].id}});
  Check(game.Seat(kB).piles.discard == 1 && game.Seat(kB).piles.exhaust == 1,
        "Discovery+ must remove exhaust");
  game.Send(kA, EndTurnCommand{});
  game.Send(kB, EndTurnCommand{});
  const auto& hand = game.Seat(kB).hand;
  const auto recycled =
      std::find_if(hand.begin(), hand.end(),
                   [&](const auto& card) { return card.id == created.id; });
  Check(recycled != hand.end(),
        "chosen card must persist as a normal battle instance");
  const auto& form = game.registry.findCard(recycled->definition)->base;
  Check(recycled->energyCost ==
            (form.xCost ? game.Seat(kB).energy : form.energyCost),
        "Discovery's free cost must expire after the current turn");
}

void DiscoveryTcp() {
  namespace net = cts::network;
  namespace protocol = cts::protocol;
  constexpr protocol::RoomId room{303};
  Registry registry;
  constexpr CardDefinitionId trigger{65000};
  constexpr auto actor = TargetBinding::Actor;
  const auto select = [](std::vector<CardDefinitionId> definitions,
                         std::optional<CardZone> destination) {
    std::sort(definitions.begin(), definitions.end());
    return AutomaticCardSelectionSpec{TargetDomain::OwnHand,
                                      CardSelectionMode::All, destination,
                                      std::move(definitions)};
  };
  CardForm form;
  form.effects = {
      PrimitiveEffectSpec{
          actor,
          GenerateCardsSpec{
              {{C(7), false}, {C(7), true}}, 2, CardZone::Draw, true}},
      PrimitiveEffectSpec{actor, select({I(2), S(1)}, std::nullopt)},
      PrimitiveEffectSpec{actor, TransformSelectedCardsSpec{{C(21), true}}},
      PrimitiveEffectSpec{actor, select({C(21)}, CardZone::Draw)}};
  registry.testCard = CardDefinition{trigger, "Hidden outcomes fixture", form};
  net::HostAdventure adventure(
      registry, protocol::RunId{1},
      {{kA, kIroncladCharacter, 100, 100, {{I(2)}, {trigger}}, {}},
       {kB, kSilentCharacter, 100, 100, {{C(2)}, {S(1)}, {trigger}}, {}}});
  auto listener = net::TcpSocket::Listen("127.0.0.1", 0, 8, nullptr);
  Check(listener.IsValid(), "TCP listen failed");
  net::HostSession host(std::move(listener), room, "Host",
                        std::make_unique<net::BattleCoreAdapter>(registry));
  net::HostBattleClient local(host);
  net::GuestBattleClient guest("127.0.0.1", host.Port(), room, "Guest");
  Check(guest.Valid() && guest.StartJoin(), "TCP guest join failed");
  std::vector<BattleUpdate> hostUpdates, guestUpdates;
  const auto pump = [&](const auto& done) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(4);
    do {
      local.Poll();
      guest.Poll();
      for (auto& update : local.pollUpdates()) {
        Check(!update.stopped, "host stopped during TCP Discovery");
        hostUpdates.push_back(std::move(update));
      }
      for (auto& update : guest.pollUpdates()) {
        Check(!update.stopped, "guest stopped during TCP Discovery");
        guestUpdates.push_back(std::move(update));
      }
      if (done()) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("timed out waiting for TCP Discovery");
  };
  const auto synced = [&](BattleVersion previous) {
    const auto a = local.latestSnapshot(), b = guest.latestSnapshot();
    return a && b && a->stamp.version > previous &&
           a->stamp.version == b->stamp.version;
  };
  const auto sameSnapshot = [&] {
    const auto a = local.latestSnapshot(), b = guest.latestSnapshot();
    Check(a && b, "TCP clients did not both receive a snapshot");
    const bool guestChoice = b->pendingChoice && b->pendingChoice->owner == kB;
    auto expectedPublic = net::ToProtocol(guestChoice ? *b : *a);
    if (expectedPublic.pendingChoice) {
      expectedPublic.pendingChoice->options.clear();
      expectedPublic.pendingChoice->cardOptions.clear();
    }
    Check(
        protocol::EncodeMessage(
            protocol::SnapshotResponseMessage{std::move(expectedPublic)}) ==
            protocol::EncodeMessage(protocol::SnapshotResponseMessage{
                net::ToProtocol(guestChoice ? *a : *b)}),
        "TCP public snapshots differ or reveal the other seat's private card choice");
    return *b;
  };
  const auto command = [&](IBattleClient& client, BattleCommand message,
                           CommandState expected) {
    const auto before = sameSnapshot().stamp;
    hostUpdates.clear();
    guestUpdates.clear();
    const auto id = client.submit(before, std::move(message));
    Check(id != CommandId{}, "TCP command refused locally");
    const auto isGuest = &client == static_cast<IBattleClient*>(&guest);
    const auto& own = isGuest ? guestUpdates : hostUpdates;
    pump([&] {
      if (expected != kRejected && !synced(before.version)) return false;
      for (const auto& update : own)
        for (const auto& result : update.results)
          if (result.key.id == id && result.state == expected) return true;
      return false;
    });
    const auto after = sameSnapshot();
    Check(
        after.stamp.version == before.version + (expected == kRejected ? 0 : 1),
        "TCP command published wrong version");
    return after;
  };
  pump([&] { return host.GuestJoined() && guest.JoinAccepted(); });
  Check(guest.SendReady(true) && local.SetLocalReady(true),
        "TCP lobby ready failed");
  pump([&] {
    const auto lobby = host.CurrentRoom();
    return lobby.players.size() == 2 && lobby.players[0].ready &&
           lobby.players[1].ready;
  });
  Check(adventure.StartRoomBattle(host, protocol::BattleId{1},
                                  protocol::AdventureRoomId{1}, 2026,
                                  {net::ToProtocol(kEnemy)}),
        "TCP battle start failed");
  pump([&] { return synced(0); });
  const auto start = sameSnapshot();
  const auto& cards = start.players.at(1).hand;
  const auto discovery =
      std::find_if(cards.begin(), cards.end(),
                   [](const auto& card) { return card.definition == C(2); });
  Check(discovery != cards.end(), "TCP guest is missing Discovery");
  const auto wait =
      command(guest, PlayCardCommand{discovery->id, {}}, kWaiting);
  std::size_t requestEvents = 0;
  for (const auto& update : guestUpdates)
    if (update.frame)
      for (const auto& event : update.frame->events) {
        Check(!std::holds_alternative<CardChangedEvent>(event.data),
              "TCP Discovery options are not real acquisitions");
        if (const auto* requested =
                std::get_if<ChoiceRequestedEvent>(&event.data)) {
          ++requestEvents;
          Check(requested->choice.rule.domain == TargetDomain::GeneratedCards &&
                    requested->choice.cardOptions.size() == 3,
                "TCP choice event is missing its virtual card faces");
        }
      }
  Check(
      requestEvents == 1 && wait.pendingChoice &&
          wait.pendingChoice->owner == kB &&
          wait.pendingChoice->rule.domain == TargetDomain::GeneratedCards &&
          wait.pendingChoice->cardOptions.size() == 3 &&
          wait.players[1].piles.draw == start.players[1].piles.draw &&
          wait.players[1].piles.discard == start.players[1].piles.discard,
      "TCP Discovery must project known options without fabricating cards in any pile");
  const auto request = wait.pendingChoice->request;
  const auto virtualCard = wait.pendingChoice->cardOptions.at(1);
  command(local, ChooseCardsCommand{request, {virtualCard.id}}, kRejected);
  command(guest, ChooseCardsCommand{request, {discovery->id}}, kRejected);
  const auto resolved =
      command(guest, ChooseCardsCommand{request, {virtualCard.id}},
              CommandState::Resolved);
  const auto& hand = resolved.players[1].hand;
  Check(
      !resolved.pendingChoice && resolved.players[1].piles.exhaust == 1 &&
          std::any_of(hand.begin(), hand.end(),
                      [&](const auto& card) {
                        return card.id != virtualCard.id &&
                               card.definition == virtualCard.definition &&
                               card.energyCost == 0;
                      }),
      "TCP selection did not resume the original effect and generate the chosen real instance");
  const auto checkAcquisition = [&](const std::vector<BattleUpdate>& updates) {
    std::size_t count = 0;
    for (const auto& update : updates)
      if (update.frame)
        for (const auto& event : update.frame->events) {
          Check(!std::holds_alternative<CardDrawnEvent>(event.data),
                "TCP generated card falsely triggered a draw");
          const auto* change = std::get_if<CardChangedEvent>(&event.data);
          if (!change) continue;
          ++count;
          Check(
              change->player == kB &&
                  change->kind == CardChangeKind::Acquired &&
                  change->zone == CardZone::Hand && !change->previous &&
                  change->card.id != virtualCard.id &&
                  change->card.definition == virtualCard.definition &&
                  change->card.energyCost == 0 &&
                  std::any_of(hand.begin(), hand.end(),
                              [&](const auto& card) {
                                return card.id == change->card.id;
                              }),
              "TCP acquisition must match the real instance, including its free cost");
        }
    Check(count == 1, "each peer receives exactly one committed acquisition");
  };
  checkAcquisition(hostUpdates);
  checkAcquisition(guestUpdates);

  const auto verifyHidden = [&](IBattleClient& client, std::size_t seat,
                                CardDefinitionId beforeFace) {
    const auto before = sameSnapshot();
    const auto find = [&](CardDefinitionId id) {
      const auto& cards = before.players[seat].hand;
      const auto card =
          std::find_if(cards.begin(), cards.end(),
                       [&](const auto& c) { return c.definition == id; });
      Check(card != cards.end(), "missing TCP hidden-outcome fixture card");
      return card->id;
    };
    const auto transformed = find(beforeFace);
    const auto after = command(client, PlayCardCommand{find(trigger), {}},
                               CommandState::Resolved);
    Check(
        after.players[seat].piles.draw == 3 && !after.pendingChoice,
        "two random gains and the replacement belong to the owner's hidden pile");
    const auto inspect = [&](const std::vector<BattleUpdate>& updates,
                             bool owned) {
      std::vector<bool> forms;
      std::size_t summaries = 0;
      auto sequence = before.lastEvent;
      for (const auto& update : updates)
        if (update.frame)
          for (const auto& event : update.frame->events) {
            Check(event.sequence == ++sequence,
                  "private TCP notices must not produce sync gaps");
            Check(!std::holds_alternative<CardChangedEvent>(event.data) &&
                      !std::holds_alternative<CardDrawnEvent>(event.data),
                  "hidden results must not publish an instance");
            if (const auto* moved = std::get_if<CardMovedEvent>(&event.data))
              Check(moved->card.id != transformed,
                    "same-frame TCP move exposed the hidden mapping");
            if (const auto* changes =
                    std::get_if<PrivateCardChangeEvent>(&event.data)) {
              ++summaries;
              Check(changes->outcomes.size() == (owned ? 3 : 0),
                    "other seat must get a neutral placeholder");
              if (!owned) continue;
              for (const auto& change : changes->outcomes) {
                Check(change.player == before.players[seat].player,
                      "private TCP outcome had wrong owner");
                if (change.kind == CardChangeKind::Acquired) {
                  Check(change.result.definition == C(7),
                        "wrong generated face");
                  forms.push_back(change.result.upgraded);
                } else {
                  Check(change.kind == CardChangeKind::Transformed &&
                            change.result.definition == C(21) &&
                            change.result.upgraded,
                        "wrong replacement face/form");
                }
              }
            }
          }
      Check(summaries == 1 && sequence == after.lastEvent,
            "both seats acknowledge the same private event sequence");
      Check(forms.size() == (owned ? 2 : 0) &&
                std::is_sorted(forms.begin(), forms.end()),
            "private gains are sorted by face, not mutation order");
      return forms;
    };
    const auto hostForms = inspect(hostUpdates, seat == 0);
    const auto guestForms = inspect(guestUpdates, seat == 1);
    return seat == 0 ? hostForms : guestForms;
  };
  const auto guestForms = verifyHidden(guest, 1, S(1));
  const auto hostForms = verifyHidden(local, 0, I(2));
  command(local, EndTurnCommand{}, CommandState::Resolved);
  const auto next = command(guest, EndTurnCommand{}, CommandState::Resolved);
  for (std::size_t seat = 0; seat < 2; ++seat) {
    std::vector<bool> drawnForms;
    for (const auto& card : next.players[seat].hand)
      if (card.definition == C(7)) drawnForms.push_back(card.upgraded);
    std::sort(drawnForms.begin(), drawnForms.end());
    Check(drawnForms == (seat == 0 ? hostForms : guestForms),
          "private TCP results must match subsequent legal draws");
  }
}

void ColorlessPoolAndReplacement() {
  const auto& registry = BattleContent();
  const auto pool = registry.colorlessPool(ColorlessPool::AllColorless,
                                           kIroncladCharacter, false);
  const auto duo = registry.colorlessPool(ColorlessPool::AllColorless,
                                          kSilentCharacter, true);
  std::set<CardDefinitionId> distinct;
  Check(pool.size() == 58 && duo.size() == 58,
        "colorless RNG requires all 58 definitions in solo and co-op");
  for (std::size_t i = 0; i < pool.size(); ++i) {
    Check(pool[i].definition == duo[i].definition && !pool[i].upgraded &&
              registry.findCard(pool[i].definition) &&
              distinct.insert(pool[i].definition).second,
          "colorless pool has unavailable or duplicate identities");
  }
  Check(
      distinct.count(C(55)) && distinct.count(C(63)) && !distinct.count(C(71)),
      "wrong colorless membership");
  // 用两次独立的 1/58 抽样复现重复结果，避免统计断言。
  std::uint64_t seed = 0;
  std::size_t index = 0;
  for (;; ++seed) {
    PlayerState probe;
    DrawSystem::SeedShuffleRandom(probe, seed, 0);
    index = card_detail::RandomIndex(probe.effectRandom, 58);
    if (index == card_detail::RandomIndex(probe.effectRandom, 58)) break;
    Check(seed < 10000, "could not produce a deterministic duplicate");
  }
  Deck full(10, {I(2)});
  full.front() = {C(7), true};
  Fight burst;
  burst.Start(full, {}, seed);
  burst.Play(C(7));
  const auto overflow = burst.battle.pileCards(kA, CardZone::Discard);
  Check(burst.Seat().hand.size() == 10 &&
            burst.Seat().hand.back().definition == pool[index].definition &&
            overflow.size() == 1 &&
            overflow.front().definition == pool[index].definition &&
            overflow.front().id != burst.Seat().hand.back().id &&
            !burst.Events<CardDrawnEvent>(),
        "C007+ must generate with replacement and overflow without drawing");

  Fight magnet;
  magnet.registry.heroes[0].drawPerTurn = 1;
  magnet.Start({{C(31), true}}, {}, seed);
  magnet.Play(C(31));
  magnet.Send(kA, EndTurnCommand{});
  Check(
      magnet.Seat().hand.size() == 1 &&
          magnet.Seat().hand.front().definition == pool[index].definition &&
          !magnet.Seat().hand.front().upgraded &&
          !magnet.Events<CardDrawnEvent>(),
      "Magnetism+ must generate exactly one base form at turn start, not draw it");
}

void DamageBlock() {
  for (const bool upgraded : {false, true}) {
    Fight game;
    game.registry.first.maxHp = 2;
    game.registry.first.openingBlock = 3;
    game.Start({{C(40), upgraded}}, {}, 0, true, true);
    game.Send(kA, UsePotionCommand{static_cast<PotionDefinitionId>(
                                       PotionId::DuplicationPotion),
                                   {},
                                   0});
    game.Play(C(40));
    Check(
        game.Seat().combatant.block == 5 &&
            !game.frame.snapshot.enemies.front().combatant.hp &&
            game.frame.snapshot.enemies.back().combatant.hp == 500,
        "C040 may use only actual block and HP lost; no overkill or stale replay damage");
  }
  Fight game;
  game.registry.first.openingBlock = 20;
  game.Start({{C(40)}});
  game.Play(C(40));
  Check(game.Seat().combatant.block == 7 &&
            game.frame.snapshot.enemies.front().combatant.hp == 500,
        "C040 must include fully blocked damage");
}

void AttackPools() {
  Fight calamity;
  calamity.Start({{I(1)}, {I(2)}}, {{C(59), true}, {S(1)}, {S(2)}});
  calamity.Play(C(59), kB);
  calamity.Play(I(1));
  calamity.Play(S(2), kB);
  Check(calamity.Seat(kB).hand.size() == 1,
        "teammate attacks and own skills cannot trigger Calamity");
  calamity.Play(S(1), kB);
  const auto generated = calamity.Seat(kB).hand;
  Check(generated.size() == 1 && !calamity.Events<CardDrawnEvent>(),
        "one real attack must produce exactly one non-draw");
  const auto& info = *FindCardInfo(generated.front().definition);
  Check(info.pool == CardPool::Silent && info.IsCharacterReward(true) &&
            info.kind == CardKind::Attack && !generated.front().upgraded,
        "Calamity used a non-owner or non-reward attack pool");
  const auto& registry = BattleContent();
  for (const auto kind : {ColorlessPool::Discovery, ColorlessPool::Jackpot}) {
    const auto hasCoopOnly = [](const auto& candidates) {
      return std::any_of(
          candidates.begin(), candidates.end(),
          [](const auto& card) { return card.definition == S(403); });
    };
    Check(!hasCoopOnly(registry.colorlessPool(kind, kSilentCharacter, false)) &&
              hasCoopOnly(registry.colorlessPool(kind, kSilentCharacter, true)),
          "character reward pools must obey the active solo/co-op mode");
  }

  for (const bool upgraded : {false, true}) {
    Fight jackpot;
    Deck full(10, {S(2)});
    full.front() = {C(64), upgraded};
    jackpot.Start({{I(2)}}, full);
    jackpot.Play(C(64), kB);
    const auto& hand = jackpot.Seat(kB).hand;
    auto cards = jackpot.battle.pileCards(kB, CardZone::Discard);
    Check(hand.size() == 10 && cards.size() == 3 &&
              cards.back().definition == C(64) &&
              !jackpot.Events<CardDrawnEvent>() &&
              jackpot.frame.snapshot.enemies.front().combatant.hp ==
                  (upgraded ? 470 : 475),
          "Jackpot damage/pile overflow mismatch");
    cards.pop_back();
    cards.push_back(hand.back());
    for (const auto& card : cards) {
      const auto& reward = *FindCardInfo(card.definition);
      Check(reward.pool == CardPool::Silent && reward.IsCharacterReward(true) &&
                reward.baseCost == 0 && card.upgraded == upgraded,
            "Jackpot must filter base fixed-zero cost before upgrading");
    }
  }
  // 每次重放均独立执行整张牌，按出牌次数而非命中段数计数。
  Fight replay;
  replay.Start({{C(59)}, {I(1)}}, {}, 21, false, true);
  replay.Play(C(59));
  replay.Send(
      kA,
      UsePotionCommand{
          static_cast<PotionDefinitionId>(PotionId::DuplicationPotion), {}, 0});
  replay.Play(I(1));
  Check(replay.Events<CardPlayedEvent>() == 2 && replay.Seat().hand.size() == 2,
        "each real replayed attack must proc Calamity exactly once");
}

void CalamityAutoplayReshuffle() {
  // 三个能力包括两次 C013 自动出牌和灾厄。首次耗尽抽牌堆，生成的攻击牌溢出，第二次补牌时再将其洗回。
  Deck deck(14, {I(1)});
  deck[0] = deck[1] = {C(13)};
  deck[2] = {C(59), true};
  for (std::uint64_t seed = 0; seed < 32; ++seed) {
    Fight game;
    game.Start(deck, {}, seed);
    const auto& opening = game.Seat().hand;
    if (std::count_if(
            opening.begin(), opening.end(),
            [](const auto& card) { return card.definition == C(13); }) != 2 ||
        std::none_of(opening.begin(), opening.end(),
                     [](const auto& card) { return card.definition == C(59); }))
      continue;
    game.Play(C(13));
    game.Play(C(13));
    game.Play(C(59));
    game.Send(kA, EndTurnCommand{});
    for (const auto& event : game.frame.events) {
      const auto* hidden = std::get_if<PrivateCardChangeEvent>(&event.data);
      if (!hidden) continue;
      const auto draw = game.battle.pileCards(kA, CardZone::Draw);
      Check(
          hidden->outcomes.size() == 1 && draw.size() == 1 &&
              hidden->outcomes.front().player == kA &&
              hidden->outcomes.front().kind == CardChangeKind::Acquired &&
              hidden->outcomes.front().result.definition ==
                  draw.front().definition &&
              !hidden->outcomes.front().result.upgraded,
          "Calamity's shuffled acquisition must be reported only as a private face");
      for (const auto& other : game.frame.events) {
        if (const auto* change = std::get_if<CardChangedEvent>(&other.data))
          Check(change->card.id != draw.front().id,
                "Calamity's hidden instance must not appear in public changes");
      }
      return;
    }
  }
  Check(false, "could not reproduce Calamity's hidden reshuffled acquisition");
}

void Entropy() {
  const auto& registry = BattleContent();
  using Kind = ColorlessPool;
  const auto statuses = registry.colorlessPool(
      Kind::Transform, kIroncladCharacter, false, Special(4));
  Check(
      statuses.size() == 1 && statuses.front().definition == Special(5) &&
          !statuses.front().upgraded &&
          registry
              .colorlessPool(Kind::Transform, kIroncladCharacter, false,
                             Special(7))
              .empty() &&
          registry
              .colorlessPool(Kind::Transform, kIroncladCharacter, false,
                             Special(8))
              .empty() &&
          registry
              .colorlessPool(Kind::Transform, kIroncladCharacter, false,
                             Special(2))
              .empty(),
      "Entropy must not cross categories, offer Bell, or involve special tokens");
  Fight game;
  // 上一轮清理后灼烧仍在，带虚无的熔融金属已移除。
  game.Start(
      {{C(60), true}, {I(2), true}, {Special(5)}, {Special(8)}, {Special(2)}});
  game.Play(C(60));
  const auto upgraded = game.Find(I(2));
  const auto status = game.Find(Special(5));
  game.Send(kA, EndTurnCommand{}, kWaiting);
  const auto prompt = game.Choice();
  Check(prompt.rule.domain == TargetDomain::OwnHand &&
            prompt.cardOptions.size() == 2 &&
            game.Events<CardDrawnEvent>() == 4,
        "Entropy must use only eligible post-refill hand cards");
  game.Send(kA, ChooseCardsCommand{prompt.request, {game.Find(Special(8)).id}},
            kRejected);
  game.Send(kA, ChooseCardsCommand{prompt.request, {upgraded.id}});
  const auto& hand = game.Seat().hand;
  const auto after =
      std::find_if(hand.begin(), hand.end(),
                   [&](const auto& card) { return card.id == upgraded.id; });
  Check(after != hand.end() && after->definition != upgraded.definition &&
            !after->upgraded &&
            FindCardInfo(after->definition)->pool == CardPool::Ironclad &&
            FindCardInfo(after->definition)->IsCharacterReward(false) &&
            game.Find(Special(5)).id == status.id &&
            !game.Events<CardDrawnEvent>(),
        "Entropy must transform only the selected original instance");
  Check(game.Events<CardChangedEvent>() == 1 &&
            !game.Events<PrivateCardChangeEvent>(),
        "an ordinary visible Entropy result uses the existing public notice");
  for (const auto& event : game.frame.events) {
    if (const auto* change = std::get_if<CardChangedEvent>(&event.data)) {
      Check(change->player == kA &&
                change->kind == CardChangeKind::Transformed &&
                change->previous &&
                change->previous->definition == upgraded.definition &&
                change->previous->upgraded && change->card.id == upgraded.id &&
                change->card.definition == after->definition,
            "public Entropy notice includes the actual before and after forms");
    }
  }

  Fight skip;
  skip.Start({{C(60)}, {Special(7)}, {Special(8)}, {Special(2)}});
  skip.Play(C(60));
  skip.Send(kA, EndTurnCommand{});
  Check(!skip.frame.snapshot.pendingChoice && skip.Seat().hand.size() == 3,
        "no legal Entropy candidate must skip without blocking the turn");
}

class TurnStart final : public GameAction {
 public:
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    QueueCardTriggers(context, EntityId{1}, CardTiming::TurnStart);
    return StepCompleted{};
  }
};

void FullReturn() {
  for (const auto definition : {C(51), C(58)}) {
    for (const auto from :
         {CardZone::Draw, CardZone::Discard, CardZone::Exhaust}) {
      BattleState state;
      state.stamp = {BattleId{1}, 2, 1};
      state.phase = BattlePhase::NextRound;
      state.content = &BattleContent();
      auto& player = state.players.emplace_back();
      player.player = kA;
      player.entity = EntityId{1};
      player.hp = player.maxHp = 100;
      for (std::uint64_t i = 1; i <= CardPiles::kMaxHandSize; ++i) {
        player.piles.hand.push_back(CardInstanceId{i});
        state.cardInstances.push_back({CardInstanceId{i}, I(2), kA});
      }
      const CardInstanceId id{11};
      state.cardInstances.push_back({id, definition, kA});
      (from == CardZone::Draw      ? player.piles.draw
       : from == CardZone::Discard ? player.piles.discard
                                   : player.piles.exhaust)
          .push_back(id);
      CardTriggerSpec spec{CardTiming::TurnStart, CardResponse::ReturnCard, 1};
      spec.once = true;
      player.triggers.push_back({spec, id, 2});
      ActionExecutor executor(state);
      executor.begin(std::make_unique<TurnStart>());
      Check(
          executor.runUntilBlocked() == ExecutorState::Idle &&
              player.piles.hand.size() == 10 && player.piles.draw.empty() &&
              (from == CardZone::Exhaust
                   ? player.piles.exhaust
                   : player.piles.discard) == std::vector<CardInstanceId>{id} &&
              player.roundHistory.extraDrawn == 0 &&
              player.roundHistory.normalDrawn == 0 &&
              player.roundHistory.cardsDiscarded == 0,
          "full-hand C051/C058 must route the actual instance to discard unless exhausted, without draw/discard triggers");
    }
  }
}
}  // namespace

int main() {
  const std::pair<const char*, void (*)()> tests[] = {
      {"Discovery", Discovery},
      {"DiscoveryTcp", DiscoveryTcp},
      {"RandomColorless and Magnetism", ColorlessPoolAndReplacement},
      {"DamageBlock", DamageBlock},
      {"Calamity and Jackpot", AttackPools},
      {"Calamity autoplay reshuffle", CalamityAutoplayReshuffle},
      {"Entropy", Entropy},
      {"FullReturn", FullReturn}};
  bool passed = true;
  for (const auto& [name, test] : tests) {
    try {
      test();
    } catch (const std::exception& error) {
      std::cerr << name << ": " << error.what() << '\n';
      passed = false;
    }
  }
  return passed ? 0 : 1;
}
