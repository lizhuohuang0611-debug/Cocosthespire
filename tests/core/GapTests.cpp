/***************************************************************************
  文件名称：GapTests.cpp
  功    能：检查公开战斗接口中的资源和牌堆操作。
  调用关系：CTest的cts_gap_tests；链接生产核心和协议库。
  说    明：测试内容使用已有EventTestRegistry，不修改B的正式注册表。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <variant>
#include <vector>

#include "Core/Contracts/BattleSystem.h"
#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"
#include "EventTestRegistry.h"

/***************************************************************************
  函数名称：RunGapRuleTests
  功    能：执行缺口规则测试用例。
  输入参数：无。
  返 回 值：无。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
void RunGapRuleTests();
namespace {
namespace b = cts::battle;
namespace n = cts::network;
namespace p = cts::protocol;
namespace f = cts::test::event_fixture;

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
  函数名称：FindCard
  功    能：计算b牌实例编号中的查找牌。
  输入参数：snap：b战斗快照参数；def：定义。
  返 回 值：对应的卡牌实例编号。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
b::CardInstanceId FindCard(const b::BattleSnapshot& snap,
                           b::CardDefinitionId def) {
  const auto& hand = snap.players.at(0).hand;
  const auto it =
      std::find_if(hand.begin(), hand.end(),
                   [def](const auto& card) { return card.definition == def; });
  Require(it != hand.end(), "Expected card absent");
  return it->id;
}
/***************************************************************************
  函数名称：Count
  功    能：获取数量信息。
  输入参数：frame：当前状态帧。
  返 回 值：数量。
  说    明：供缺口相关用例使用。
 ***************************************************************************/
template <typename Event>
std::size_t Count(const b::BattleFrame& frame) {
  return static_cast<std::size_t>(std::count_if(
      frame.events.begin(), frame.events.end(), [](const auto& event) {
        return std::holds_alternative<Event>(event.data);
      }));
}

/***************************************************************************
  函数名称：CheckWire
  功    能：将实际战斗帧转换、编码、解码并还原，核对两个新增事件及帧内容。
  输入参数：frame：当前状态帧。
  返 回 值：无。
  说    明：使用D的正式Codec和ProtocolConversions，不模拟网络数据格式。
 ***************************************************************************/
void CheckWire(const b::BattleFrame& frame) {
  const auto protocol_frame = n::ToProtocol(frame);
  const auto bytes =
      p::EncodeMessage(p::Message{p::BattleFrameMessage{protocol_frame}});
  p::FrameDecoder decoder;
  decoder.Append(bytes.data(), bytes.size());
  p::FrameHeader header;
  std::vector<std::uint8_t> payload;
  Require(decoder.Next(&header, &payload) == p::FrameStatus::Ok &&
              header.version == p::kProtocolVersion,
          "Frame version");
  p::Message decoded;
  Require(p::DecodeMessage(header.type, payload.data(), payload.size(),
                           decoded) == p::DecodeStatus::Ok,
          "Decode resource events");
  Require(p::EncodeMessage(decoded) == bytes,
          "Wire bytes changed on round trip");
  const auto restored =
      n::ToBattle(std::get<p::BattleFrameMessage>(decoded).frame);
  Require(Count<b::EnergyGainedEvent>(restored) == 1 &&
              Count<b::HpHealedEvent>(restored) == 1,
          "Missing converted resource events");
  for (const auto& event : restored.events) {
    if (const auto* value = std::get_if<b::EnergyGainedEvent>(&event.data)) {
      Require(value->player == f::kA && value->amount == 2,
              "Energy delta lost");
    }
    if (const auto* value = std::get_if<b::HpHealedEvent>(&event.data)) {
      Require(value->player == f::kA && value->amount == 2, "Heal delta lost");
    }
  }
  std::cout
      << "[PASS] wire: actual resource event fields and version round trip\n";
}

/***************************************************************************
  函数名称：CheckPublicResources
  功    能：验证一张真实注册定义在公共出牌入口中回能、治疗及重复提交。
  输入参数：无。
  返 回 值：无。
  说    明：测试卡仅用于行为验收，不伪装成B已发布卡牌。
 ***************************************************************************/
void CheckPublicResources() {
  f::Registry registry;
  registry.character.baseMaxHp = 80;
  b::CardDefinition resource;
  resource.id = b::CardDefinitionId{100};
  resource.base.energyCost = 1;
  resource.base.effects = {
      {b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainEnergySpec{2}}},
      {b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::HealSpec{6}}}};
  registry.cards.push_back(resource);
  auto setup = f::Setup({{resource.id, false}});
  setup.players[0].hp = 78;
  setup.players[0].maxHp = 80;
  b::BattleSystem core(registry);
  const auto started = core.start(setup);
  Require(!started.error && !started.update.stopped &&
              started.update.frame.has_value(),
          "Public start");
  const auto snap = core.snapshot();
  b::CommandEnvelope envelope{
      snap.stamp, f::kA, b::CommandId{1}, 1,
      b::PlayCardCommand{FindCard(snap, resource.id), {}}};
  const auto update = core.submit(f::kA, envelope);
  Require(update.frame.has_value() && !update.stopped &&
              core.snapshot().players[0].energy == 4 &&
              core.snapshot().players[0].combatant.hp == 80,
          "Resource card resolved via public entry");
  Require(Count<b::EnergyGainedEvent>(*update.frame) == 1 &&
              Count<b::HpHealedEvent>(*update.frame) == 1,
          "Actual resource event counts");
  const auto version = core.snapshot().stamp.version;
  Require(!core.submit(f::kA, envelope).frame &&
              core.snapshot().stamp.version == version &&
              core.snapshot().players[0].energy == 4,
          "Replay cannot duplicate resource gains");
  CheckWire(*update.frame);
  std::cout
      << "[PASS] public: card cost, healing cap, resource events and duplicate submission\n";
}

/***************************************************************************
  函数名称：CheckPublicTopDeck
  功    能：验证公开堆顶牌组的行为。
  输入参数：无。
  返 回 值：无。
  说    明：验证真实实例身份、公开事件和恢复后的顺序，不直接写BattleState。
 ***************************************************************************/
void CheckPublicTopDeck() {
  f::Registry registry;
  b::CardDefinition prep;
  prep.id = b::CardDefinitionId{101};
  prep.base.energyCost = 1;
  prep.base.effects = {
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::GainBlockSpec{7}},
      b::PrimitiveEffectSpec{
          b::TargetBinding::Actor,
          b::RequestChoiceSpec{{b::TargetDomain::OwnHand, 1, 1}}},
      b::PrimitiveEffectSpec{b::TargetBinding::ChoiceTargets,
                             b::MoveChosenCardsSpec{b::CardZone::Draw}},
      b::PrimitiveEffectSpec{b::TargetBinding::Actor, b::DrawCardsSpec{1}}};
  registry.cards.push_back(prep);
  b::BattleSystem core(registry);
  const auto started =
      core.start(f::Setup({{prep.id, false}, {f::kStrike, false}}));
  Require(!started.error && !started.update.stopped && started.update.frame,
          "Topdeck start");
  const auto snap = core.snapshot();
  const auto selected = FindCard(snap, f::kStrike);
  const auto waiting =
      core.submit(f::kA, {snap.stamp, f::kA, b::CommandId{1}, 1,
                          b::PlayCardCommand{FindCard(snap, prep.id), {}}});
  Require(waiting.frame && waiting.frame->snapshot.pendingChoice &&
              waiting.frame->snapshot.players[0].combatant.block == 7,
          "Wait after initial effect");
  const auto wait = waiting.frame->snapshot;
  const auto resumed = core.submit(
      f::kA, {wait.stamp, f::kA, b::CommandId{2}, 2,
              b::ChooseCardsCommand{wait.pendingChoice->request, {selected}}});
  Require(resumed.frame && !resumed.stopped &&
              !resumed.frame->snapshot.pendingChoice &&
              FindCard(resumed.frame->snapshot, f::kStrike) == selected,
          "Selected exact instance drawn back");
  bool moved = false;
  bool drawn = false;
  for (const auto& event : resumed.frame->events) {
    if (const auto* move = std::get_if<b::CardMovedEvent>(&event.data)) {
      if (move->card.id == selected && move->from == b::CardZone::Hand &&
          move->to == b::CardZone::Draw)
        moved = true;
    }
    if (const auto* draw = std::get_if<b::CardDrawnEvent>(&event.data)) {
      if (draw->card.id == selected) {
        Require(moved, "Draw must follow topdeck move");
        drawn = true;
      }
    }
  }
  Require(moved && drawn, "Missing topdeck or draw event");
  std::cout
      << "[PASS] public: choice -> topdeck -> same-instance draw with actual ordered events\n";
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查公开战斗接口中的资源和牌堆操作。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  bool ok = true;
  for (auto test :
       {RunGapRuleTests, CheckPublicResources, CheckPublicTopDeck}) {
    try {
      test();
    } catch (const std::exception& error) {
      std::cerr << "[FAIL] " << error.what() << '\n';
      ok = false;
    }
  }
  return ok ? 0 : 1;
}
