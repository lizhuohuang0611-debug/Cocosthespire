/***************************************************************************
  文件名称：Gap4PublicTests.cpp
  功    能：检查双阶段敌人的公开状态、命令去重和消息编解码。
  调用关系：CTS新增独立测试目标，链接生产Core/Network/Protocol。
  说    明：通过构造测试输入并核对结果检查测试用例。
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
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；msg：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* msg) {
  if (!ok) throw std::runtime_error(msg);
}
/***************************************************************************
  函数名称：Count
  功    能：获取数量信息。
  输入参数：frame：当前状态帧。
  返 回 值：数量。
  说    明：供缺口4公开相关用例使用。
 ***************************************************************************/
template <class E>
std::size_t Count(const b::BattleFrame& frame) {
  return std::count_if(
      frame.events.begin(), frame.events.end(),
      [](const auto& x) { return std::holds_alternative<E>(x.data); });
}
/***************************************************************************
  函数名称：CheckWire
  功    能：验证传输的行为。
  输入参数：frame：当前状态帧。
  返 回 值：b战斗状态帧。
  说    明：处理过程中调用 p::EncodeMessage、n::ToProtocol、decoder.Append。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：Check
  功    能：检查双阶段敌人的公开状态、命令去重和消息编解码。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 core.start、f::Setup、Require。
 ***************************************************************************/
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
  功    能：检查双阶段敌人的公开状态、命令去重和消息编解码。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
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
