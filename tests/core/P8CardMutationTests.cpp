/***************************************************************************
  文件名称：P8CardMutationTests.cpp
  功    能：检查战斗内生成、复制和变换卡牌。
  调用关系：独立CTest目标，连接生产Core、Network、Protocol。
  说    明：测试牌不进入B的正式目录；真实房主入口与低层原子批次分别验证。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/CardMutationSystem.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"
#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"
#include "EventTestRegistry.h"

namespace {
namespace b = cts::battle;
namespace f = cts::test::event_fixture;
namespace n = cts::network;
namespace p = cts::protocol;
constexpr b::CardDefinitionId kGenerated{901};
constexpr b::CardDefinitionId kGenerator{902};
constexpr b::CardDefinitionId kCopy{903};
constexpr b::CardDefinitionId kTransform{904};
constexpr b::CardDefinitionId kRandom{905};
constexpr b::CardDefinitionId kMissing{999};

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
  函数名称：CountEvents
  功    能：取得数量事件。
  输入参数：frame：当前状态帧。
  返 回 值：数量事件。
  说    明：供P8牌变换相关用例使用。
 ***************************************************************************/
template <typename E>
std::size_t CountEvents(const b::BattleFrame& frame) {
  return static_cast<std::size_t>(std::count_if(
      frame.events.begin(), frame.events.end(),
      [](const auto& event) { return std::holds_alternative<E>(event.data); }));
}

/***************************************************************************
  函数名称：Changes
  功    能：计算b牌变化事件列表中的变化。
  输入参数：events：本次发布的事件列表。
  返 回 值：b牌变化事件列表。
  说    明：供P8牌变换相关用例使用。
 ***************************************************************************/
std::vector<b::CardChangedEvent> Changes(
    const std::vector<b::BattleEvent>& events) {
  std::vector<b::CardChangedEvent> changes;
  for (const auto& event : events) {
    if (const auto* changed = std::get_if<b::CardChangedEvent>(&event.data))
      changes.push_back(*changed);
  }
  return changes;
}

/***************************************************************************
  函数名称：AddCard
  功    能：添加牌。
  输入参数：registry：供查找定义和规则的内容注册表；id：卡牌定义编号；effects：按声明顺序排列的效果。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void AddCard(f::Registry& registry, b::CardDefinitionId id,
             std::vector<b::EffectSpec> effects) {
  b::CardDefinition card{};
  card.id = id;
  card.base.effects = std::move(effects);
  card.upgraded = card.base;
  registry.cards.push_back(std::move(card));
}
/***************************************************************************
  函数名称：Configure
  功    能：配置f注册表。
  输入参数：registry：供查找定义和规则的内容注册表。
  返 回 值：无。
  说    明：处理过程中调用 AddCard。
 ***************************************************************************/
void Configure(f::Registry& registry) {
  registry.enemy.maxHp = 200;
  AddCard(registry, kGenerated,
          {b::PrimitiveEffectSpec{b::TargetBinding::AllLivingEnemies,
                                  b::DealDamageSpec{6}}});
  registry.cards.back().upgraded->effects = {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingEnemies, b::DealDamageSpec{9}}};
  AddCard(
      registry, kGenerator,
      {b::PrimitiveEffectSpec{
          b::TargetBinding::Actor,
          b::GenerateCardsSpec{{{kGenerated, true}}, 3, b::CardZone::Hand}}});
  AddCard(registry, kCopy,
          {b::PrimitiveEffectSpec{b::TargetBinding::Actor,
                                  b::CopyCardsSpec{b::CardCopySource::Resolving,
                                                   1, b::CardZone::Discard}}});
  b::AutomaticCardSelectionSpec choose;
  choose.domain = b::TargetDomain::OwnHand;
  choose.mode = b::CardSelectionMode::All;
  choose.destination = std::nullopt;
  choose.allowedDefinitions = std::vector<b::CardDefinitionId>{f::kStrike};
  AddCard(registry, kTransform,
          {b::PrimitiveEffectSpec{b::TargetBinding::Actor, choose},
           b::PrimitiveEffectSpec{
               b::TargetBinding::Actor,
               b::TransformSelectedCardsSpec{{kGenerated, true}}}});
  AddCard(registry, kRandom,
          {b::PrimitiveEffectSpec{
              b::TargetBinding::AllLivingPlayers,
              b::GenerateCardsSpec{{{kGenerated, false}, {kGenerated, true}},
                                   4,
                                   b::CardZone::Hand}}});
}

/***************************************************************************
  函数名称：Start
  功    能：启动当前测试场景。
  输入参数：core：执行战斗规则的核心对象；setup：本场战斗的入场配置。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 core.start、Require、core.snapshot。
 ***************************************************************************/
b::BattleSnapshot Start(b::BattleSystem& core, const b::BattleSetup& setup) {
  const auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame, "start");
  return core.snapshot();
}
/***************************************************************************
  函数名称：FindHand
  功    能：计算b牌视图中的查找手牌。
  输入参数：player：玩家席位标识；def：定义。
  返 回 值：供界面读取的卡牌视图。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
b::CardView FindHand(const b::PlayerView& player, b::CardDefinitionId def) {
  const auto it =
      std::find_if(player.hand.begin(), player.hand.end(),
                   [def](const auto& card) { return card.definition == def; });
  Require(it != player.hand.end(), "card missing in hand");
  return *it;
}
/***************************************************************************
  函数名称：Submit
  功    能：向被测接口提交操作。
  输入参数：core：执行战斗规则的核心对象；sequence：消息序号；command：待提交的战斗操作。
  返 回 值：b战斗状态帧。
  说    明：处理过程中调用 core.snapshot、core.submit、Require。
 ***************************************************************************/
b::BattleFrame Submit(b::BattleSystem& core, b::ClientSequence sequence,
                      b::BattleCommand command) {
  const auto snap = core.snapshot();
  const auto update =
      core.submit(f::kA, {snap.stamp, f::kA, b::CommandId{sequence}, sequence,
                          std::move(command)});
  Require(!update.stopped && update.frame && !update.results.empty() &&
              update.results.front().state == b::CommandState::Resolved,
          "command must resolve and publish");
  return *update.frame;
}
/***************************************************************************
  函数名称：WireRoundTrip
  功    能：取得传输轮次行程。
  输入参数：frame：当前状态帧。
  返 回 值：b战斗状态帧。
  说    明：处理过程中调用 p::EncodeMessage、n::ToProtocol、decoder.Append。
 ***************************************************************************/
b::BattleFrame WireRoundTrip(const b::BattleFrame& frame) {
  const auto bytes =
      p::EncodeMessage(p::Message{p::BattleFrameMessage{n::ToProtocol(frame)}});
  p::FrameDecoder decoder;
  decoder.Append(bytes.data(), bytes.size());
  p::FrameHeader header;
  std::vector<std::uint8_t> payload;
  p::Message decoded;
  Require(decoder.Next(&header, &payload) == p::FrameStatus::Ok &&
              header.version == p::kProtocolVersion,
          "frame decode");
  Require(p::DecodeMessage(header.type, payload.data(), payload.size(),
                           decoded) == p::DecodeStatus::Ok &&
              p::EncodeMessage(decoded) == bytes,
          "wire round trip");
  return n::ToBattle(std::get<p::BattleFrameMessage>(decoded).frame);
}

/***************************************************************************
  函数名称：CheckGenerateAndPlay
  功    能：验证满手分流、新定义可正常出牌及公开快照同步。
  输入参数：无。
  返 回 值：无。
  说    明：目标牌从未在入场牌组出现；造牌不产生虚假抽牌事件。
 ***************************************************************************/
void CheckGenerateAndPlay() {
  f::Registry registry;
  Configure(registry);
  registry.character.drawPerTurn = 10;
  std::vector<b::DeckEntry> deck(9, {f::kStrike, false});
  deck.push_back({kGenerator, false});
  b::BattleSystem core(registry);
  const auto before = Start(core, f::Setup(deck));
  Require(before.players[0].hand.size() == 10, "opening full hand");
  const auto generator = FindHand(before.players[0], kGenerator);
  const b::CommandEnvelope command{before.stamp, f::kA, b::CommandId{1}, 1,
                                   b::PlayCardCommand{generator.id, {}}};
  const auto update = core.submit(f::kA, command);
  Require(!update.stopped && update.frame, "generate update");
  const auto wire = WireRoundTrip(*update.frame);
  const auto& player = wire.snapshot.players[0];
  const auto generated = FindHand(player, kGenerated);
  Require(player.hand.size() == 10 && player.piles.discard == 3 &&
              player.piles.draw == 0 && generated.upgraded &&
              static_cast<std::uint64_t>(generated.id) > 10 &&
              generated.energyCost == 0,
          "one generated card in hand, two overflow plus generator in discard");
  Require(CountEvents<b::CardDrawnEvent>(wire) == 0 &&
              CountEvents<b::CardPlayedEvent>(wire) == 1 &&
              CountEvents<b::CardMovedEvent>(wire) == 1,
          "creation is not drawing or moving");
  const auto changes = Changes(wire.events);
  Require(changes.size() == 3,
          "each acquired instance of the same definition is announced");
  std::set<b::CardInstanceId> acquisitions;
  for (std::size_t i = 0; i < changes.size(); ++i) {
    const auto& event = changes[i];
    Require(
        event.player == f::kA && event.kind == b::CardChangeKind::Acquired &&
            !event.previous && event.card.definition == kGenerated &&
            event.card.upgraded && event.card.energyCost == 0 &&
            acquisitions.insert(event.card.id).second &&
            event.zone == (i == 0 ? b::CardZone::Hand : b::CardZone::Discard),
        "acquisition has authoritative owner, card and actual zone");
  }
  Require(changes[0].card.id == generated.id,
          "the acquired hand card matches the snapshot");
  const auto replay = core.submit(f::kA, command);
  Require(!replay.stopped && !replay.frame &&
              core.snapshot().stamp.version == wire.snapshot.stamp.version,
          "duplicate command must not generate again");
  const auto attack = Submit(core, 2, b::PlayCardCommand{generated.id, {}});
  Require(attack.snapshot.enemies[0].combatant.hp == 191 &&
              attack.snapshot.players[0].hand.size() == 9,
          "generated upgrade playable");
  const auto next = Submit(core, 3, b::EndTurnCommand{});
  Require(next.snapshot.stamp.round == before.stamp.round + 1,
          "generated definitions valid during turn cleanup and reshuffle");
}

/***************************************************************************
  函数名称：CheckCopy
  功    能：复制结算中的牌到弃牌区，再洗回和抽取。
  输入参数：无。
  返 回 值：无。
  说    明：复制不重放效果；原实例、新实例分离，升级形态不丢失。
 ***************************************************************************/
void CheckCopy() {
  f::Registry registry;
  Configure(registry);
  b::BattleSystem core(registry);
  const auto before = Start(core, f::Setup({{kCopy, true}}));
  const auto id = before.players[0].hand[0].id;
  const auto copy = Submit(core, 1, b::PlayCardCommand{id, {}});
  Require(copy.snapshot.players[0].hand.empty() &&
              copy.snapshot.players[0].piles.discard == 2 &&
              CountEvents<b::CardPlayedEvent>(copy) == 1,
          "copy without replay");
  const auto changes = Changes(WireRoundTrip(copy).events);
  Require(
      changes.size() == 1 && changes[0].player == f::kA &&
          changes[0].kind == b::CardChangeKind::Acquired &&
          changes[0].zone == b::CardZone::Discard && changes[0].card.id != id &&
          changes[0].card.definition == kCopy && changes[0].card.upgraded &&
          !changes[0].previous,
      "copy acquires a fresh instance without exposing a previous form or source");
  const auto next = Submit(core, 2, b::EndTurnCommand{});
  Require(CountEvents<b::CardChangedEvent>(next) == 0 &&
              CountEvents<b::CardDrawnEvent>(next) == 2,
          "subsequent ordinary draws of these cards are not acquisition");
  const auto& hand = next.snapshot.players[0].hand;
  Require(hand.size() == 2 && hand[0].id != hand[1].id &&
              hand[0].definition == kCopy && hand[1].definition == kCopy &&
              hand[0].upgraded && hand[1].upgraded &&
              (hand[0].id == id || hand[1].id == id),
          "copy independent upgraded instance");
}

/***************************************************************************
  函数名称：CheckTransform
  功    能：验证按筛选结果原位变化且公开卡面与后续出牌正确。
  输入参数：无。
  返 回 值：无。
  说    明：不改变手牌相对顺序，不把变化误报成移动或抽牌。
 ***************************************************************************/
void CheckTransform() {
  f::Registry registry;
  Configure(registry);
  b::BattleSystem core(registry);
  const auto before = Start(core, f::Setup({{kTransform, false},
                                            {f::kStrike, false},
                                            {f::kStrike, true},
                                            {f::kDraw, false}}));
  const auto generator = FindHand(before.players[0], kTransform);
  std::vector<b::CardInstanceId> expected;
  for (const auto& card : before.players[0].hand) {
    if (card.id != generator.id) expected.push_back(card.id);
  }
  const auto frame =
      WireRoundTrip(Submit(core, 1, b::PlayCardCommand{generator.id, {}}));
  const auto& hand = frame.snapshot.players[0].hand;
  Require(hand.size() == expected.size(), "transform preserves count");
  for (std::size_t i = 0; i < hand.size(); ++i) {
    Require(hand[i].id == expected[i],
            "transform preserves instance and order");
    if (hand[i].definition != f::kDraw) {
      Require(hand[i].definition == kGenerated && hand[i].upgraded,
              "selected cards replaced with requested form");
    }
  }
  Require(CountEvents<b::CardDrawnEvent>(frame) == 0 &&
              CountEvents<b::CardMovedEvent>(frame) == 1,
          "only original played card moves to discard");
  const auto changes = Changes(frame.events);
  Require(changes.size() == 2, "one transform fact per selected instance");
  std::set<b::CardInstanceId> transformed;
  for (const auto& change : changes) {
    const auto& oldHand = before.players[0].hand;
    const auto original = std::find_if(
        oldHand.begin(), oldHand.end(),
        [&](const auto& card) { return card.id == change.card.id; });
    Require(
        original != oldHand.end() &&
            transformed.insert(change.card.id).second &&
            change.kind == b::CardChangeKind::Transformed &&
            change.player == f::kA && change.zone == b::CardZone::Hand &&
            change.previous &&
            change.previous->definition == original->definition &&
            change.previous->upgraded == original->upgraded &&
            change.card.definition == kGenerated && change.card.upgraded &&
            change.card.energyCost == 0,
        "transform preserves identity and identifies the actual previous and current forms");
  }
  const auto attack =
      Submit(core, 2,
             b::PlayCardCommand{
                 FindHand(frame.snapshot.players[0], kGenerated).id, {}});
  Require(attack.snapshot.enemies[0].combatant.hp == 191,
          "transformed card playable");
}

/***************************************************************************
  函数名称：CheckGroupRandom
  功    能：验证分组随机的行为。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Configure、f::Setup、Start。
 ***************************************************************************/
void CheckGroupRandom() {
  f::Registry registry;
  Configure(registry);
  auto setup = f::Setup({{kRandom, false}});
  setup.players.push_back(
      {f::kB, f::kCharacter, 50, 60, {{f::kStrike, false}}, {}});
  b::BattleSystem a(registry), repeat(registry);
  const auto first = Start(a, setup);
  const auto second = Start(repeat, setup);
  const auto x =
      Submit(a, 1, b::PlayCardCommand{first.players[0].hand[0].id, {}});
  const auto y =
      Submit(repeat, 1, b::PlayCardCommand{second.players[0].hand[0].id, {}});
  Require(x.snapshot.players[0].hand.size() == 4 &&
              x.snapshot.players[1].hand.size() == 5,
          "four cards per living seat");
  const auto changes = Changes(WireRoundTrip(x).events);
  Require(changes.size() == 8,
          "each seat receives an acquisition event for each created card");
  for (const auto& change : changes) {
    const auto& seat = x.snapshot.players[change.player == f::kA ? 0 : 1];
    Require(change.player == seat.player && change.zone == b::CardZone::Hand &&
                change.kind == b::CardChangeKind::Acquired &&
                std::any_of(seat.hand.begin(), seat.hand.end(),
                            [&](const auto& card) {
                              return card.id == change.card.id &&
                                     card.definition ==
                                         change.card.definition &&
                                     card.upgraded == change.card.upgraded;
                            }),
            "acquisition is attributed to its actual seat");
  }
  std::set<b::CardInstanceId> ids;
  for (std::size_t seat = 0; seat < x.snapshot.players.size(); ++seat) {
    const auto& left = x.snapshot.players[seat].hand;
    const auto& right = y.snapshot.players[seat].hand;
    for (std::size_t i = 0; i < left.size(); ++i) {
      Require(ids.insert(left[i].id).second && left[i].id == right[i].id &&
                  left[i].definition == right[i].definition &&
                  left[i].upgraded == right[i].upgraded,
              "deterministic unique cards");
    }
  }
}
/***************************************************************************
  函数名称：CheckCommittedVisibility
  功    能：验证已提交可见性的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Configure、AddCard、select。
 ***************************************************************************/
void CheckCommittedVisibility() {
  f::Registry registry;
  Configure(registry);
  // 弃牌区新增的两张牌中，一张在提交前被抽取，另一张因洗牌隐藏。同时覆盖直接生成到抽牌堆和隐藏定向变形。
  using b::CardZone;
  constexpr auto actor = b::TargetBinding::Actor;
  const auto select = [](b::CardDefinitionId id,
                         std::optional<CardZone> destination) {
    return b::AutomaticCardSelectionSpec{b::TargetDomain::OwnHand,
                                         b::CardSelectionMode::All, destination,
                                         std::vector{id}};
  };
  AddCard(
      registry, kMissing,
      {b::PrimitiveEffectSpec{actor, b::GenerateCardsSpec{{{kGenerated, false},
                                                           {kGenerated, true}},
                                                          2,
                                                          CardZone::Discard}},
       b::PrimitiveEffectSpec{actor, b::DrawCardsSpec{1}},
       b::PrimitiveEffectSpec{actor, b::GenerateCardsSpec{{{kGenerated, false},
                                                           {kGenerated, true}},
                                                          2,
                                                          CardZone::Draw,
                                                          true}},
       b::PrimitiveEffectSpec{
           actor,
           b::GenerateCardsSpec{{{kGenerator, false}}, 1, CardZone::Draw}},
       b::PrimitiveEffectSpec{actor, select(f::kStrike, std::nullopt)},
       b::PrimitiveEffectSpec{actor,
                              b::TransformSelectedCardsSpec{{kCopy, true}}},
       b::PrimitiveEffectSpec{actor, select(kCopy, CardZone::Draw)}});
  b::BattleSystem core(registry);
  const auto before =
      Start(core, f::Setup({{kMissing, false}, {f::kStrike, false}}));
  const auto input = FindHand(before.players[0], kMissing);
  const auto source = FindHand(before.players[0], f::kStrike);
  const auto frame =
      WireRoundTrip(Submit(core, 1, b::PlayCardCommand{input.id, {}}));
  const auto changes = Changes(frame.events);
  const auto& seat = frame.snapshot.players[0];
  Require(
      seat.piles.draw == 5 && seat.hand.size() == 1 &&
          CountEvents<b::CardDrawnEvent>(frame) == 1 &&
          CountEvents<b::PileReshuffledEvent>(frame) == 1 &&
          changes.size() == 1 && changes[0].card.id == seat.hand[0].id &&
          changes[0].zone == CardZone::Discard,
      "public acquisition and ordinary draw survive; hidden mappings do not");
  Require(CountEvents<b::PrivateCardChangeEvent>(frame) == 1,
          "hidden notices share one event");
  const auto& summary =
      std::get<b::PrivateCardChangeEvent>(frame.events.back().data);
  const auto actual = core.pileCards(f::kA, CardZone::Draw);
  std::vector<bool> expectedForms, summaryForms;
  for (const auto& card : actual)
    if (card.definition == kGenerated) expectedForms.push_back(card.upgraded);
  for (const auto& change : summary.outcomes) {
    Require(change.player == f::kA, "all outcomes attributed to their owner");
    if (change.kind == b::CardChangeKind::Acquired) {
      Require(change.result.definition == kGenerated,
              "fixed Draw effect stays out of the summary");
      summaryForms.push_back(change.result.upgraded);
    }
  }
  Require(
      summary.outcomes.size() == 4 && expectedForms.size() == 3 &&
          summaryForms == expectedForms &&
          summary.outcomes.back().kind == b::CardChangeKind::Transformed &&
          summary.outcomes.back().result.definition == kCopy &&
          summary.outcomes.back().result.upgraded,
      "sorted hidden faces match three actual gains and the targeted replacement");
  auto sequence = before.lastEvent;
  for (const auto& event : frame.events) {
    Require(event.sequence == ++sequence,
            "filtered events leave no sequence gap");
    if (const auto* moved = std::get_if<b::CardMovedEvent>(&event.data))
      Require(
          moved->card.id != source.id,
          "same-frame move cannot expose the hidden replacement or position");
  }
  Require(sequence == frame.snapshot.lastEvent,
          "snapshot acknowledges only the published event batch");
}

/***************************************************************************
  函数名称：CheckFaultedCommand
  功    能：验证故障命令的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Configure、AddCard、Start。
 ***************************************************************************/
void CheckFaultedCommand() {
  f::Registry registry;
  Configure(registry);
  AddCard(
      registry, kMissing,
      {b::PrimitiveEffectSpec{b::TargetBinding::Actor,
                              b::GenerateCardsSpec{{{kGenerated, false}}, 1}},
       b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainBlockSpec{1}},
       b::PrimitiveEffectSpec{
           b::TargetBinding::Actor,
           b::GainBlockSpec{std::numeric_limits<int>::max()}}});
  b::BattleSystem core(registry);
  const auto before = Start(core, f::Setup({{kMissing, false}}));
  const auto update = core.submit(
      f::kA, {before.stamp, f::kA, b::CommandId{1}, 1,
              b::PlayCardCommand{before.players[0].hand[0].id, {}}});
  Require(update.stopped == b::BattleStopReason::InternalFault &&
              !update.frame && core.snapshot().lastEvent == before.lastEvent,
          "fault cannot publish the earlier acquisition");
}

/***************************************************************************
  函数名称：CheckInvalidSetup
  功    能：验证无效入场配置的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Configure、AddCard、Require。
 ***************************************************************************/
void CheckInvalidSetup() {
  f::Registry registry;
  Configure(registry);
  AddCard(
      registry, kMissing,
      {b::PrimitiveEffectSpec{
          b::TargetBinding::Actor,
          b::GenerateCardsSpec{
              {{b::CardDefinitionId{1000}, false}}, 1, b::CardZone::Hand}}});
  b::BattleSystem core(registry);
  Require(core.start(f::Setup({{kMissing, false}})).error ==
              b::SetupError::InvalidContent,
          "unknown explicit definition rejected");
}

/***************************************************************************
  函数名称：CheckAtomicBatch
  功    能：直接检查低层批次失败回滚、固定生成随机流、历史快照及终局门槛。
  输入参数：无。
  返 回 值：无。
  说    明：手动场景只用于规则层不变量；不替代真实房主入口用例。
 ***************************************************************************/
void CheckAtomicBatch() {
  f::Registry registry;
  Configure(registry);
  b::BattleState state;
  state.phase = b::BattlePhase::PlayerAction;
  state.events.Enable(registry);
  b::PlayerState player;
  player.player = f::kA;
  player.entity = b::EntityId{101};
  player.hp = player.maxHp = 50;
  const b::CardInstanceId old{1};
  player.piles.hand = {old};
  player.lastDrawn = {old};
  player.lastSelection =
      b::CardSelectionRecord{b::CardZone::Hand, std::nullopt, {old}};
  state.players.push_back(player);
  state.cardInstances.push_back({old, f::kStrike, f::kA, false});
  state.nextCardInstanceId = 2;
  const auto rng = player.effectRandom;
  const auto shuffle = player.shuffleRandom;
  const auto enemy = state.enemyDecisionRandom;
  Require(!b::CardMutationSystem::Generate(
              state, registry, {f::kA},
              {{{kGenerated, true}, {kMissing, false}}, 2, b::CardZone::Hand}),
          "invalid pool rejected atomically");
  Require(state.cardInstances.size() == 1 &&
              state.generatedCardDefinitions.empty() &&
              state.nextCardInstanceId == 2 &&
              state.players[0].effectRandom == rng,
          "failed pool has no partial writes or random advance");
  state.nextCardInstanceId = std::numeric_limits<std::uint64_t>::max() - 1;
  Require(
      !b::CardMutationSystem::Generate(
          state, registry, {f::kA},
          {{{kGenerated, true}, {kGenerated, false}}, 2, b::CardZone::Hand}),
      "ID limit causes entire batch rollback");
  Require(state.cardInstances.size() == 1 &&
              state.generatedCardDefinitions.empty() &&
              state.nextCardInstanceId ==
                  std::numeric_limits<std::uint64_t>::max() - 1 &&
              state.players[0].effectRandom == rng,
          "mid-batch failure atomic");
  Require(state.events.BuildBatch(state.stamp).empty(),
          "failed batches leave no new event");
  state.nextCardInstanceId = 2;
  Require(b::CardMutationSystem::Generate(
              state, registry, {f::kA},
              {{{kGenerated, true}}, 1, b::CardZone::Hand, false, true}) &&
              state.cardInstances.back().inky,
          "fixed generation sets ink");
  Require(state.players[0].effectRandom == rng &&
              state.players[0].shuffleRandom == shuffle &&
              state.enemyDecisionRandom == enemy &&
              state.players[0].roundHistory.extraDrawn == 0 &&
              state.players[0].roundHistory.cardsDiscarded == 0,
          "no random or history pollution");
  state.cardInstances[0].inky = true;
  Require(b::CardMutationSystem::Copy(state, registry, f::kA,
                                      {b::CardCopySource::LastSelection}) &&
              state.cardInstances.back().inky &&
              state.cardInstances.back().id != old,
          "copy inherits ink");
  Require(b::CardMutationSystem::Transform(state, registry, f::kA,
                                           {{kGenerated, true}}),
          "transform");
  Require(
      state.cardInstances[0].id == old &&
          state.cardInstances[0].definition == kGenerated &&
          !state.cardInstances[0].inky && state.cardInstances.back().inky &&
          state.players[0].lastSelection->viewsBeforeMutation &&
          state.players[0]
                  .lastSelection->viewsBeforeMutation->front()
                  .definition == f::kStrike &&
          state.players[0].lastSelection->viewsBeforeMutation->front().inky &&
          state.players[0].lastDrawnBeforeMutation &&
          state.players[0].lastDrawnBeforeMutation->front().definition ==
              f::kStrike,
      "historical views remain original");
  const auto changes = Changes(state.events.BuildBatch(state.stamp));
  Require(
      changes.size() == 3 && changes[0].card.inky && changes[1].card.inky &&
          !changes[2].card.inky,
      "event projection includes actual instance ink for generation, copy, and replacement");
  state.phase = b::BattlePhase::VictorySettlement;
  Require(!b::CardMutationSystem::Generate(
              state, registry, {f::kA},
              {{{kGenerated, true}}, 1, b::CardZone::Hand}) &&
              state.cardInstances.size() == 3,
          "no generation after victory lock");
}

/***************************************************************************
  函数名称：CheckOtherTransformZones
  功    能：验证其他变换牌区的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Configure、state.events.Enable、Require。
 ***************************************************************************/
void CheckOtherTransformZones() {
  f::Registry registry;
  Configure(registry);
  b::BattleState state;
  state.phase = b::BattlePhase::PlayerAction;
  state.events.Enable(registry);
  auto& player = state.players.emplace_back();
  player.player = f::kA;
  player.hp = player.maxHp = 50;
  const b::CardInstanceId hand{1}, draw{2}, discard{3}, exhaust{4};
  player.piles.hand = {hand};
  player.piles.draw = {draw};
  player.piles.discard = {discard};
  player.piles.exhaust = {exhaust};
  for (const auto id : {hand, draw, discard, exhaust}) {
    state.cardInstances.push_back({id, f::kStrike, f::kA, true});
  }
  state.nextCardInstanceId = 5;
  Require(b::CardMutationSystem::ReplaceInPiles(state, registry, f::kA,
                                                f::kStrike, kGenerated, 1),
          "enemy replacement and removal succeeds");
  const auto replaced = Changes(state.events.BuildBatch(state.stamp));
  Require(
      replaced.size() == 1 && replaced.front().card.id == discard &&
          replaced.front().zone == b::CardZone::Discard &&
          replaced.front().previous &&
          replaced.front().previous->definition == f::kStrike &&
          replaced.front().previous->upgraded &&
          replaced.front().card.definition == kGenerated &&
          !replaced.front().card.upgraded,
      "enemy mutation reports discard only, not hidden draw or removed hand cards");
  state.events.Discard();
  player.lastSelection =
      b::CardSelectionRecord{b::CardZone::Exhaust, std::nullopt, {exhaust}};
  Require(b::CardMutationSystem::Transform(state, registry, f::kA,
                                           {{f::kStrike, false}}) &&
              b::CardMutationSystem::Transform(state, registry, f::kA,
                                               {{f::kStrike, false}}),
          "same-definition form change and subsequent no-op both succeed");
  const auto changes = Changes(state.events.BuildBatch(state.stamp));
  Require(changes.size() == 1 && changes.front().card.id == exhaust &&
              changes.front().zone == b::CardZone::Exhaust &&
              changes.front().previous &&
              changes.front().previous->definition == f::kStrike &&
              changes.front().previous->upgraded &&
              !changes.front().card.upgraded,
          "exhausted form change announced once; same form is a no-op");
  state.events.Discard();
  player.lastSelection =
      b::CardSelectionRecord{b::CardZone::Draw, std::nullopt, {draw}};
  Require(b::CardMutationSystem::Transform(state, registry, f::kA,
                                           {{f::kStrike, false}}) &&
              b::CardMutationSystem::Copy(
                  state, registry, f::kA,
                  {b::CardCopySource::LastSelection, 1, b::CardZone::Draw}) &&
              player.piles.draw.size() == 2,
          "targeted transform and fixed copy into Draw succeed");
  state.events.FinalizeCardChanges(state);
  const auto hidden = state.events.BuildBatch(state.stamp);
  const auto* summary =
      hidden.size() == 1
          ? std::get_if<b::PrivateCardChangeEvent>(&hidden.front().data)
          : nullptr;
  Require(
      summary && summary->outcomes.size() == 1 &&
          summary->outcomes.front().kind == b::CardChangeKind::Transformed &&
          summary->outcomes.front().result.definition == f::kStrike &&
          !summary->outcomes.front().result.upgraded,
      "only the targeted hidden transform has a private face; the fixed copy remains unannounced");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查战斗内生成、复制和变换卡牌。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckGenerateAndPlay();
    CheckCopy();
    CheckTransform();
    CheckGroupRandom();
    CheckCommittedVisibility();
    CheckFaultedCommand();
    CheckInvalidSetup();
    CheckAtomicBatch();
    CheckOtherTransformZones();
    std::cout
        << "[PASS] P8 G generation, copy, transform, protocol, atomicity\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
