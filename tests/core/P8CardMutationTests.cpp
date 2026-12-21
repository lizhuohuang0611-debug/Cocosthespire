/***************************************************************************
  文件名称：P8CardMutationTests.cpp
  功    能：验收动态卡牌定义、满手分流、复制/变牌、随机流及公开协议。
  调用关系：独立 CTest 目标，连接生产 Core、Network、Protocol。
  说    明：测试牌不进入 B 的正式目录；真实房主入口与低层原子批次分别验证。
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
  函数名称：Require / CountEvents
  功    能：检查真实断言，统计指定公开事件。
  输入参数：实际条件和说明，或已发布的帧。
  返 回 值：无或事件数量。
  说    明：Release 同样执行断言。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}
template <typename E>
std::size_t CountEvents(const b::BattleFrame& frame) {
  return static_cast<std::size_t>(std::count_if(frame.events.begin(),
      frame.events.end(), [](const auto& event) {
        return std::holds_alternative<E>(event.data);
      }));
}

/***************************************************************************
  函数名称：AddCard / Configure
  功    能：向测试注册表增加零费牌，并登记可生成但不在初始牌组的定义。
  输入参数：registry、id、effects。
  返 回 值：无。
  说    明：全部定义登记后才启动真实战斗，不在战斗中修改注册表。
 ***************************************************************************/
void AddCard(f::Registry& registry, b::CardDefinitionId id,
             std::vector<b::EffectSpec> effects) {
  b::CardDefinition card{};
  card.id = id;
  card.base.effects = std::move(effects);
  card.upgraded = card.base;
  registry.cards.push_back(std::move(card));
}
void Configure(f::Registry& registry) {
  registry.enemy.maxHp = 200;
  AddCard(registry, kGenerated, {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingEnemies, b::DealDamageSpec{6}}});
  registry.cards.back().upgraded->effects = {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingEnemies, b::DealDamageSpec{9}}};
  AddCard(registry, kGenerator, {b::PrimitiveEffectSpec{
      b::TargetBinding::Actor,
      b::GenerateCardsSpec{{{kGenerated, true}}, 3, b::CardZone::Hand}}});
  AddCard(registry, kCopy, {b::PrimitiveEffectSpec{
      b::TargetBinding::Actor,
      b::CopyCardsSpec{b::CardCopySource::Resolving, 1, b::CardZone::Discard}}});
  b::AutomaticCardSelectionSpec choose;
  choose.domain = b::TargetDomain::OwnHand;
  choose.mode = b::CardSelectionMode::All;
  choose.destination = std::nullopt;
  choose.allowedDefinitions = std::vector<b::CardDefinitionId>{f::kStrike};
  AddCard(registry, kTransform, {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, choose},
      b::PrimitiveEffectSpec{b::TargetBinding::Actor,
          b::TransformSelectedCardsSpec{{kGenerated, true}}}});
  AddCard(registry, kRandom, {b::PrimitiveEffectSpec{
      b::TargetBinding::AllLivingPlayers,
      b::GenerateCardsSpec{{{kGenerated, false}, {kGenerated, true}},
                           4, b::CardZone::Hand}}});
}

/***************************************************************************
  函数名称：Start / FindHand / Submit / WireRoundTrip
  功    能：构造真实房主战斗，查找实例，提交命令并验证协议字节往返。
  输入参数：真实战斗、可信配置、查询条件或原始帧。
  返 回 值：实际数据副本。
  说    明：不直接写入公开战斗内部状态。
 ***************************************************************************/
b::BattleSnapshot Start(b::BattleSystem& core, const b::BattleSetup& setup) {
  const auto start = core.start(setup);
  Require(!start.error && !start.update.stopped && start.update.frame, "start");
  return core.snapshot();
}
b::CardView FindHand(const b::PlayerView& player, b::CardDefinitionId def) {
  const auto it = std::find_if(player.hand.begin(), player.hand.end(),
      [def](const auto& card) { return card.definition == def; });
  Require(it != player.hand.end(), "card missing in hand");
  return *it;
}
b::BattleFrame Submit(b::BattleSystem& core, b::ClientSequence sequence,
                      b::BattleCommand command) {
  const auto snap = core.snapshot();
  const auto update = core.submit(f::kA, {snap.stamp, f::kA,
      b::CommandId{sequence}, sequence, std::move(command)});
  Require(!update.stopped && update.frame && !update.results.empty() &&
      update.results.front().state == b::CommandState::Resolved,
      "command must resolve and publish");
  return *update.frame;
}
b::BattleFrame WireRoundTrip(const b::BattleFrame& frame) {
  const auto bytes = p::EncodeMessage(p::Message{p::BattleFrameMessage{n::ToProtocol(frame)}});
  p::FrameDecoder decoder;
  decoder.Append(bytes.data(), bytes.size());
  p::FrameHeader header;
  std::vector<std::uint8_t> payload;
  p::Message decoded;
  Require(decoder.Next(&header, &payload) == p::FrameStatus::Ok &&
      header.version == p::kProtocolVersion, "frame decode");
  Require(p::DecodeMessage(header.type, payload.data(), payload.size(), decoded) ==
      p::DecodeStatus::Ok && p::EncodeMessage(decoded) == bytes, "wire round trip");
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
      static_cast<std::uint64_t>(generated.id) > 10 && generated.energyCost == 0,
      "one generated card in hand, two overflow plus generator in discard");
  Require(CountEvents<b::CardDrawnEvent>(wire) == 0 &&
      CountEvents<b::CardPlayedEvent>(wire) == 1, "creation is not drawing");
  const auto replay = core.submit(f::kA, command);
  Require(!replay.stopped && !replay.frame &&
      core.snapshot().stamp.version == wire.snapshot.stamp.version,
      "duplicate command must not generate again");
  const auto attack = Submit(core, 2, b::PlayCardCommand{generated.id, {}});
  Require(attack.snapshot.enemies[0].combatant.hp == 191 &&
      attack.snapshot.players[0].hand.size() == 9, "generated upgrade playable");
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
      CountEvents<b::CardPlayedEvent>(copy) == 1, "copy without replay");
  const auto next = Submit(core, 2, b::EndTurnCommand{});
  const auto& hand = next.snapshot.players[0].hand;
  Require(hand.size() == 2 && hand[0].id != hand[1].id &&
      hand[0].definition == kCopy && hand[1].definition == kCopy &&
      hand[0].upgraded && hand[1].upgraded &&
      (hand[0].id == id || hand[1].id == id), "copy independent upgraded instance");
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
      {f::kStrike, false}, {f::kStrike, true}, {f::kDraw, false}}));
  const auto generator = FindHand(before.players[0], kTransform);
  std::vector<b::CardInstanceId> expected;
  for (const auto& card : before.players[0].hand) {
    if (card.id != generator.id) expected.push_back(card.id);
  }
  const auto frame = WireRoundTrip(Submit(core, 1,
      b::PlayCardCommand{generator.id, {}}));
  const auto& hand = frame.snapshot.players[0].hand;
  Require(hand.size() == expected.size(), "transform preserves count");
  for (std::size_t i = 0; i < hand.size(); ++i) {
    Require(hand[i].id == expected[i], "transform preserves instance and order");
    if (hand[i].definition != f::kDraw) {
      Require(hand[i].definition == kGenerated && hand[i].upgraded,
          "selected cards replaced with requested form");
    }
  }
  Require(CountEvents<b::CardDrawnEvent>(frame) == 0 &&
      CountEvents<b::CardMovedEvent>(frame) == 1,
      "only original played card moves to discard");
  const auto attack = Submit(core, 2,
      b::PlayCardCommand{FindHand(frame.snapshot.players[0], kGenerated).id, {}});
  Require(attack.snapshot.enemies[0].combatant.hp == 191,
      "transformed card playable");
}

/***************************************************************************
  函数名称：CheckGroupRandom / CheckInvalidSetup
  功    能：验证多人分别生成、同种子复现及非法显式定义预检。
  输入参数：无。
  返 回 值：无。
  说    明：随机池允许重复抽取，但实例 ID 仍全局唯一。
 ***************************************************************************/
void CheckGroupRandom() {
  f::Registry registry;
  Configure(registry);
  auto setup = f::Setup({{kRandom, false}});
  setup.players.push_back({f::kB, f::kCharacter, 50, 60,
                           {{f::kStrike, false}}, {}});
  b::BattleSystem a(registry), repeat(registry);
  const auto first = Start(a, setup);
  const auto second = Start(repeat, setup);
  const auto x = Submit(a, 1, b::PlayCardCommand{first.players[0].hand[0].id, {}});
  const auto y = Submit(repeat, 1, b::PlayCardCommand{second.players[0].hand[0].id, {}});
  Require(x.snapshot.players[0].hand.size() == 4 &&
      x.snapshot.players[1].hand.size() == 5, "four cards per living seat");
  std::set<b::CardInstanceId> ids;
  for (std::size_t seat = 0; seat < x.snapshot.players.size(); ++seat) {
    const auto& left = x.snapshot.players[seat].hand;
    const auto& right = y.snapshot.players[seat].hand;
    for (std::size_t i = 0; i < left.size(); ++i) {
      Require(ids.insert(left[i].id).second && left[i].id == right[i].id &&
          left[i].definition == right[i].definition &&
          left[i].upgraded == right[i].upgraded, "deterministic unique cards");
    }
  }
}
void CheckInvalidSetup() {
  f::Registry registry;
  Configure(registry);
  AddCard(registry, kMissing, {b::PrimitiveEffectSpec{b::TargetBinding::Actor,
      b::GenerateCardsSpec{{{b::CardDefinitionId{1000}, false}}, 1,
                           b::CardZone::Hand}}});
  b::BattleSystem core(registry);
  Require(core.start(f::Setup({{kMissing, false}})).error ==
      b::SetupError::InvalidContent, "unknown explicit definition rejected");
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
  b::PlayerState player;
  player.player = f::kA;
  player.entity = b::EntityId{101};
  player.hp = player.maxHp = 50;
  const b::CardInstanceId old{1};
  player.piles.hand = {old};
  player.lastDrawn = {old};
  player.lastSelection = b::CardSelectionRecord{b::CardZone::Hand,
                                                std::nullopt, {old}};
  state.players.push_back(player);
  state.cardInstances.push_back({old, f::kStrike, f::kA, false});
  state.nextCardInstanceId = 2;
  const auto rng = player.effectRandom;
  const auto shuffle = player.shuffleRandom;
  const auto enemy = state.enemyDecisionRandom;
  Require(!b::CardMutationSystem::Generate(state, registry, {f::kA},
      {{{kGenerated, true}, {kMissing, false}}, 2, b::CardZone::Hand}),
      "invalid pool rejected atomically");
  Require(state.cardInstances.size() == 1 && state.generatedCardDefinitions.empty() &&
      state.nextCardInstanceId == 2 && state.players[0].effectRandom == rng,
      "failed pool has no partial writes or random advance");
  state.nextCardInstanceId = std::numeric_limits<std::uint64_t>::max() - 1;
  Require(!b::CardMutationSystem::Generate(state, registry, {f::kA},
      {{{kGenerated, true}, {kGenerated, false}}, 2, b::CardZone::Hand}),
      "ID limit causes entire batch rollback");
  Require(state.cardInstances.size() == 1 && state.generatedCardDefinitions.empty() &&
      state.nextCardInstanceId == std::numeric_limits<std::uint64_t>::max() - 1 &&
      state.players[0].effectRandom == rng, "mid-batch failure atomic");
  state.nextCardInstanceId = 2;
  Require(b::CardMutationSystem::Generate(state, registry, {f::kA},
      {{{kGenerated, true}}, 1, b::CardZone::Hand}), "fixed generation");
  Require(state.players[0].effectRandom == rng && state.players[0].shuffleRandom == shuffle &&
      state.enemyDecisionRandom == enemy && state.players[0].roundHistory.extraDrawn == 0 &&
      state.players[0].roundHistory.cardsDiscarded == 0, "no random or history pollution");
  Require(b::CardMutationSystem::Transform(state, registry, f::kA,
      {{kGenerated, true}}), "transform");
  Require(state.cardInstances[0].id == old && state.cardInstances[0].definition == kGenerated &&
      state.players[0].lastSelection->viewsBeforeMutation &&
      state.players[0].lastSelection->viewsBeforeMutation->front().definition == f::kStrike &&
      state.players[0].lastDrawnBeforeMutation &&
      state.players[0].lastDrawnBeforeMutation->front().definition == f::kStrike,
      "historical views remain original");
  state.phase = b::BattlePhase::VictorySettlement;
  Require(!b::CardMutationSystem::Generate(state, registry, {f::kA},
      {{{kGenerated, true}}, 1, b::CardZone::Hand}) && state.cardInstances.size() == 2,
      "no generation after victory lock");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行 P8.2 的真实公开入口及低层不变量测试。
  输入参数：无。
  返 回 值：成功 0，失败 1。
  说    明：测试异常输出明确原因。
 ***************************************************************************/
int main() {
  try {
    CheckGenerateAndPlay();
    CheckCopy();
    CheckTransform();
    CheckGroupRandom();
    CheckInvalidSetup();
    CheckAtomicBatch();
    std::cout << "[PASS] P8 G generation, copy, transform, protocol, atomicity\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
