/***************************************************************************
  文件名称：Gap4PublicTests.cpp
  功    能：真实公共入口、阶段事件和 D 协议转换往返测试。
  调用关系：CTS 新增独立测试目标，链接生产 Core/Network/Protocol。
  说    明：历史底座缺少 P5B，必须在实际最新项目中构建与执行。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <variant>
#include <vector>
#include "Core/Contracts/BattleSystem.h"
#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"
#include "EventTestRegistry.h"
namespace {
namespace b = cts::battle;
namespace p = cts::protocol;
namespace n = cts::network;
namespace f = cts::test::event_fixture;
/***************************************************************************
  函数名称：Require / Count / CheckWire / Check
  功    能：检查真实首段归零和终局、协议事件及快照、重复命令去重。
  输入参数：实际条件、公开帧；Check 无。
  返 回 值：无 / 数量 / 还原帧。
  说    明：事件与快照必须同一真实发布点，不写内部状态。
 ***************************************************************************/
void Require(bool ok, const char* msg) {
  if (!ok) throw std::runtime_error(msg);
}
template <class E>
std::size_t Count(const b::BattleFrame& frame) {
  return std::count_if(
      frame.events.begin(), frame.events.end(),
      [](const auto& x) { return std::holds_alternative<E>(x.data); });
}
b::BattleFrame CheckWire(const b::BattleFrame& frame) {
  auto bytes =
      p::EncodeMessage(p::Message{p::BattleFrameMessage{n::ToProtocol(frame)}});
  p::FrameDecoder decoder;
  decoder.Append(bytes.data(), bytes.size());
  p::FrameHeader header;
  std::vector<std::uint8_t> payload;
  p::Message decoded;
  Require(decoder.Next(&header, &payload) == p::FrameStatus::Ok &&
              header.version == p::kProtocolVersion,
          "decode frame");
  Require(p::DecodeMessage(header.type, payload.data(), payload.size(),
                           decoded) == p::DecodeStatus::Ok,
          "decode payload");
  Require(p::EncodeMessage(decoded) == bytes, "round trip bytes");
  return n::ToBattle(std::get<p::BattleFrameMessage>(decoded).frame);
}
void Check() {
  f::Registry registry;
  registry.enemy.maxHp = 40;
  registry.enemy.secondPhaseHp = 30;
  b::CardDefinition attack{};
  attack.id = b::CardDefinitionId{999};
  attack.base.energyCost = 0;
  attack.base.playTargets = {b::TargetDomain::LivingEnemies, 1, 1};
  attack.base.effects = {b::PrimitiveEffectSpec{
      b::TargetBinding::CommandTargets, b::DirectDamageSpec{100}}};
  registry.cards.push_back(attack);
  b::BattleSystem core(registry);
  const auto start =
      core.start(f::Setup({{attack.id, false}, {attack.id, false}}));
  Require(!start.error && !start.update.stopped && start.update.frame, "start");
  auto snap = core.snapshot();
  const auto enemy = snap.enemies.at(0).combatant.id;
  b::CommandEnvelope first{
      snap.stamp, f::kA, b::CommandId{1}, 1,
      b::PlayCardCommand{snap.players.at(0).hand.at(0).id, {enemy}}};
  auto update = core.submit(f::kA, first);
  Require(update.frame && !update.stopped, "transition update");
  auto frame = CheckWire(*update.frame);
  Require(frame.snapshot.stamp.battle == snap.stamp.battle &&
              frame.snapshot.enemies.at(0).combatant.id == enemy &&
              frame.snapshot.enemies.at(0).phase == 2 &&
              frame.snapshot.enemies.at(0).combatant.hp == 30,
          "wire phase and HP");
  Require(Count<b::EnemyPhaseChangedEvent>(frame) == 1 &&
              Count<b::EnemyDiedEvent>(frame) == 0 &&
              Count<b::BattleEndedEvent>(frame) == 0,
          "no false death/victory");
  bool direct = false;
  for (const auto& event : frame.events)
    if (const auto* damage = std::get_if<b::DamageAppliedEvent>(&event.data))
      direct = damage->kind == b::DamageKind::NonAttack && damage->hpLost == 40;
  Require(direct, "direct damage wire kind");
  Require(!core.submit(f::kA, first).frame, "duplicate no second transition");
  snap = core.snapshot();
  update = core.submit(
      f::kA, {snap.stamp, f::kA, b::CommandId{2}, 2,
              b::PlayCardCommand{snap.players.at(0).hand.at(0).id, {enemy}}});
  Require(update.frame && !update.stopped, "final update");
  frame = CheckWire(*update.frame);
  Require(frame.snapshot.outcome == b::BattleOutcome::Victory &&
              Count<b::EnemyDiedEvent>(frame) == 1 &&
              Count<b::BattleEndedEvent>(frame) == 1 &&
              Count<b::EnemyPhaseChangedEvent>(frame) == 0,
          "final victory once");
  std::cout
      << "[PASS] G4 public phase transition, direct damage, wire and replay\n";
}
}  // namespace
/***************************************************************************
  函数名称：main
  功    能：执行真实公开入口用例。
  输入参数：无。
  返 回 值：成功 0，失败 1。
  说    明：失败打印原因。
 ***************************************************************************/
int main() {
  try {
    Check();
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
