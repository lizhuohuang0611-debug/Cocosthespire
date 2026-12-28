/***************************************************************************
  文件名称：AdventureBattleClientTests.cpp
  功    能：验证冒险战斗客户端相关的行为和边界条件。
  调用关系：CTest目标cts_adventure_client_tests，链接cts_content。
  说    明：使用正式角色、正式卡牌、正式阶段Boss；不构造替身战斗核心，只为回归固定地图路线和种子，避免依赖随机地图布局。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>

#include "Content/AdventureBattleClient.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kPlayer{1};
constexpr PlayerId kOther{2};
constexpr BattleId kFirst{101};
constexpr BattleId kNext{102};
constexpr auto kSurvivor = CardId(CardPool::Silent, 4);

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：RequireLogicError
  功    能：要求逻辑错误。
  输入参数：function：Function参数；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
template <typename Function>
void RequireLogicError(Function function, const char* message) {
  try {
    function();
  } catch (const std::logic_error&) {
    return;
  }
  throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Route
  功    能：构造固定的正式房间路线，隔离随机地图布局。
  输入参数：stage：当前章节；types：阶段和房间类型。
  返 回 值：本章地图及房间连接关系。
  说    明：怪物、首领及奖励仍使用B的正式注册表。
 ***************************************************************************/
StageMap Route(int stage, std::initializer_list<RoomType> types) {
  StageMap map;
  map.stage = stage;
  map.boss = stage == 1 ? StageBoss::Taotie : StageBoss::Giant;
  for (const auto type : types) {
    const auto index = map.nodes.size();
    if (index) map.nodes.back().next.push_back(index);
    map.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return map;
}

/***************************************************************************
  类型名称：FirstPick
  功    能：为B的真实奖励池提供确定性的选择随机流。
  说    明：只决定合法候选下标，不自行生成卡牌。
 ***************************************************************************/
class FirstPick final : public DecisionRandom {
 public:
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：便于重复测试。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Require(count > 0, "Reward pool empty");
    return 0;
  }
};

/***************************************************************************
  函数名称：Current
  功    能：获取战斗快照。
  输入参数：client：客户端。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 client.latestSnapshot、Require。
 ***************************************************************************/
BattleSnapshot Current(const IBattleClient& client) {
  const auto s = client.latestSnapshot();
  Require(s.has_value(), "No current client snapshot");
  return *s;
}

/***************************************************************************
  函数名称：CheckAuthority
  功    能：验证权威的行为。
  输入参数：run：所属的冒险会话；client：客户端。
  返 回 值：无。
  说    明：处理过程中调用 run.Snapshot、Current、Require。
 ***************************************************************************/
void CheckAuthority(const AdventureRun& run, const IBattleClient& client) {
  const auto actual = run.Snapshot();
  const auto cached = Current(client);
  Require(actual.stamp.battle == cached.stamp.battle &&
              actual.stamp.round == cached.stamp.round &&
              actual.stamp.version == cached.stamp.version &&
              actual.lastEvent == cached.lastEvent &&
              actual.outcome == cached.outcome &&
              actual.players.size() == cached.players.size() &&
              actual.enemies.size() == cached.enemies.size(),
          "Adventure and client do not share authority");
  for (std::size_t i = 0; i < actual.players.size(); ++i) {
    Require(actual.players[i].combatant.hp == cached.players[i].combatant.hp &&
                actual.players[i].energy == cached.players[i].energy &&
                actual.players[i].hand.size() == cached.players[i].hand.size(),
            "Client player state differs from authority");
  }
  for (std::size_t i = 0; i < actual.enemies.size(); ++i) {
    Require(actual.enemies[i].combatant.hp == cached.enemies[i].combatant.hp,
            "Client enemy state differs from authority");
  }
}

/***************************************************************************
  函数名称：ConsumeOne
  功    能：计算战斗更新中的消耗单个。
  输入参数：client：客户端。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：处理过程中调用 client.pollUpdates、Require。
 ***************************************************************************/
BattleUpdate ConsumeOne(IBattleClient& client) {
  auto updates = client.pollUpdates();
  Require(updates.size() == 1 && client.pollUpdates().empty(),
          "Update not queued/consumed exactly once");
  return std::move(updates.front());
}

/***************************************************************************
  函数名称：CheckReceipt
  功    能：验证回执的行为。
  输入参数：update：本次处理产生的战斗更新；id：待定位的命令编号；state：命令状态的当前状态。
  返 回 值：无。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
void CheckReceipt(const BattleUpdate& update, CommandId id,
                  CommandState state) {
  const auto count = std::count_if(
      update.results.begin(), update.results.end(), [=](const auto& r) {
        return r.key.player == kPlayer && r.key.id == id && r.state == state;
      });
  Require(count == 1, "Missing or duplicated command receipt");
}

/***************************************************************************
  函数名称：CheckEvents
  功    能：验证事件的行为。
  输入参数：update：本次处理产生的战斗更新；last：上一次。
  返 回 值：无。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
void CheckEvents(const BattleUpdate& update, EventSequence& last) {
  Require(update.frame.has_value(), "Expected real frame");
  for (const auto& event : update.frame->events) {
    Require(event.sequence == ++last &&
                event.battle == update.frame->snapshot.stamp.battle &&
                event.version == update.frame->snapshot.stamp.version,
            "Events not contiguous or not from current battle");
  }
  Require(update.frame->snapshot.lastEvent == last, "lastEvent mismatch");
}

/***************************************************************************
  函数名称：PlayToEnd
  功    能：通过真实IBattleClient进行确定性基础攻击或结束回合。
  输入参数：run：所属的冒险会话；client：客户端；attack：是否当前攻击；last：上一次。
  返 回 值：真实终局快照。
  说    明：只用于固定正式战士回归路线，不是正式自动出牌系统。
 ***************************************************************************/
BattleSnapshot PlayToEnd(AdventureRun& run, IBattleClient& client, bool attack,
                         EventSequence& last) {
  for (int step = 0; step < 300; ++step) {
    const auto before = Current(client);
    if (before.outcome) return before;
    const auto& player = before.players.at(0);
    const auto target =
        std::find_if(before.enemies.begin(), before.enemies.end(),
                     [](const auto& enemy) { return enemy.combatant.hp > 0; });
    Require(target != before.enemies.end(), "No living enemy before terminal");
    BattleCommand command = EndTurnCommand{};
    if (attack) {
      for (const auto& card : player.hand) {
        const auto* info = FindCardInfo(card.definition);
        if (info && info->kind == CardKind::Attack &&
            (info->rarity == Rarity::Basic ||
             card.definition == CardId(CardPool::Ironclad, 113)) &&
            card.energyCost <= player.energy) {
          command = PlayCardCommand{card.id, {target->combatant.id}};
          break;
        }
      }
    }
    const auto id = client.submit(before.stamp, std::move(command));
    const auto update = ConsumeOne(client);
    Require(!update.stopped && !Current(client).pendingChoice,
            "Unexpected stop/choice");
    CheckReceipt(update, id, CommandState::Resolved);
    CheckEvents(update, last);
    CheckAuthority(run, client);
  }
  throw std::runtime_error("Battle exceeded step budget");
}

/***************************************************************************
  函数名称：CheckVictoryAndNextRoom
  功    能：正式战士首领战、一次性终局、实际奖励、下一阶段入场。
  输入参数：无。
  返 回 值：无。
  说    明：同时验证开战门禁、旧场次拒绝及新场命令编号重置。
 ***************************************************************************/
void CheckVictoryAndNextRoom() {
  AncientResult deck{
      ancient::C01,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 80,
      80};
  AdventureRun run({{kPlayer, kIroncladCharacter, deck}},
                   Route(1, {RoomType::Boss}), 4);
  AdventureBattleClient local(run, kPlayer);
  IBattleClient& client = local;
  Require(!client.latestSnapshot() && client.pollUpdates().empty(),
          "Client has fake initial state");
  RequireLogicError([&] { client.submit({}, EndTurnCommand{}); },
                    "Pre-start command accepted");
  Require(local.start(kFirst, 42).error.has_value() && !client.latestSnapshot(),
          "Started without room");
  Require(run.Enter(0).has_value(), "Boss room entry failed");
  const auto start = local.start(kFirst, 42);
  Require(!start.error && !start.update.stopped && start.update.frame,
          "Formal battle failed to start");
  Require(local.start(kNext, 42).error.has_value(), "Open battle overwritten");
  const auto initial = ConsumeOne(client);
  EventSequence last = 0;
  CheckEvents(initial, last);
  CheckAuthority(run, client);
  Require(Current(client).players[0].hand.size() == 5 && !local.finish(kFirst),
          "Early finish");
  const auto end = PlayToEnd(run, client, true, last);
  Require(end.outcome == BattleOutcome::Victory,
          "Formal warrior should beat fixed stage boss");
  Require(!local.cancel(kFirst) && !local.finish(kNext),
          "Terminal or wrong-ID operation accepted");
  const auto settled = local.finish(kFirst);
  Require(settled && settled->outcome == BattleOutcome::Victory &&
              !local.finish(kFirst) && !run.Finish(),
          "Duplicate terminal settlement");
  RequireLogicError([&] { client.submit(end.stamp, EndTurnCommand{}); },
                    "Command after finish accepted");
  const auto& assets = run.Resources().Players().at(0);
  Require(assets.hp == 80 && assets.gold == 149 && assets.deck.size() == 10 &&
              Current(client).players[0].combatant.hp ==
                  end.players[0].combatant.hp,
          "Permanent settlement or immutable terminal frame wrong");
  Require(!run.AdvanceStage(Route(2, {RoomType::Monster})) &&
              local.start(kNext, 42).error.has_value() &&
              Current(client).stamp.battle == kFirst,
          "Reward gate or previous view broken");
  FirstPick rng;
  const auto offer = run.OpenCards(kFirst, kPlayer, rng);
  Require(offer && !offer->HasShortfall() && !offer->choices.empty(),
          "No formal reward offer");
  const auto card = offer->choices.front();
  Require(
      run.ChooseCard(kFirst, kPlayer, 0) && !run.ChooseCard(kFirst, kPlayer, 0),
      "Reward not exactly once");
  Require(
      run.Resources().Players()[0].deck.size() == 11 &&
          run.Resources().Players()[0].deck.back().definition ==
              card.definition &&
          run.Resources().Players()[0].deck.back().upgraded == card.upgraded,
      "Permanent reward missing");
  // 选牌与首领遗物是两次独立确认。遗物未领取前不得切换地图。
  const auto relics = run.OpenBossRelics(kPlayer);
  Require(relics && relics->boss == StageBoss::Taotie && !relics->selected &&
              !run.AdvanceStage(Route(2, {RoomType::Monster})),
          "Boss relic gate missing");
  const auto relic = relics->relics[2];
  Require(run.ChooseBossRelic(kPlayer, relics->boss, relic) &&
              !run.ChooseBossRelic(kPlayer, relics->boss, relic) &&
              run.Resources().Assets(kPlayer)->relics.count(relic),
          "Boss relic not granted exactly once");
  Require(run.AdvanceStage(Route(2, {RoomType::Monster})) && run.Enter(0),
          "Next stage refused");
  Require(local.start(kFirst, 42).error.has_value(), "Old battle ID reused");
  const auto next = local.start(kNext, 42);
  Require(!next.error && !next.update.stopped && next.update.frame,
          "Next battle failed");
  const auto opening = ConsumeOne(client);
  last = 0;
  CheckEvents(opening, last);
  const auto s = Current(client);
  Require(s.stamp.battle == kNext && s.stamp.version == 1 &&
              s.players[0].combatant.hp == 80 && s.players[0].piles.draw == 6,
          "Next battle did not inherit true resources");
  const auto stale = client.submit(end.stamp, EndTurnCommand{});
  const auto rejected = ConsumeOne(client);
  CheckReceipt(rejected, stale, CommandState::Rejected);
  Require(stale == CommandId{1} &&
              rejected.results.front().error == CommandError::WrongBattle &&
              !rejected.frame && Current(client).stamp.version == 1,
          "Old frame crossed into new battle");
  const auto id = client.submit(s.stamp, EndTurnCommand{});
  const auto update = ConsumeOne(client);
  Require(id == CommandId{2} && !update.stopped, "Command ID did not restart");
  CheckReceipt(update, id, CommandState::Resolved);
  CheckEvents(update, last);
  CheckAuthority(run, client);
  Require(local.cancel(kNext), "Cleanup failed");
  std::cout
      << "[PASS] Formal warrior: shared authority, terminal, reward, next battle, stale command\n";
}

/***************************************************************************
  函数名称：FindSurvivor
  功    能：从当前公开手牌定位B的真实猎手生存者。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：实例ID（若抽到）。
  说    明：不查看隐藏牌堆顺序。
 ***************************************************************************/
std::optional<CardInstanceId> FindSurvivor(const BattleSnapshot& snapshot) {
  for (const auto& card : snapshot.players.at(0).hand) {
    if (card.definition == kSurvivor) return card.id;
  }
  return std::nullopt;
}

/***************************************************************************
  函数名称：CheckChoiceAndCancel
  功    能：正式猎手的选牌挂起、非法回应、双回执恢复、取消等待和重开。
  输入参数：无。
  返 回 值：无。
  说    明：取消时必须从Core收到实际停止及原命令中断回执。
 ***************************************************************************/
void CheckChoiceAndCancel() {
  AdventureRun run({{kPlayer, kSilentCharacter}}, Route(1, {RoomType::Boss}),
                   4);
  AdventureBattleClient local(run, kPlayer);
  IBattleClient& client = local;
  Require(run.Enter(0).has_value(), "Hunter cannot enter room");
  const auto initial_deck = run.Resources().Players()[0].deck;
  // 固定首轮能抽到生存者的种子；同一房间取消后不能换种子重抽。
  constexpr std::uint64_t seed = 1;
  constexpr BattleId battle{201};
  const auto start = local.start(battle, seed);
  Require(!start.error && !start.update.stopped && start.update.frame,
          "Hunter start failed");
  ConsumeOne(client);
  Require(Current(client).players[0].hand.size() == 7,
          "Formal Snake Ring not applied");
  auto survivor = FindSurvivor(Current(client));
  Require(survivor.has_value(), "Missing Survivor in fixed opening hand");
  auto play =
      client.submit(Current(client).stamp, PlayCardCommand{*survivor, {}});
  auto waiting = ConsumeOne(client);
  CheckReceipt(waiting, play, CommandState::WaitingForInput);
  const auto pending = Current(client).pendingChoice;
  Require(pending && pending->owner == kPlayer &&
              pending->options.size() == 6 && !pending->cardOptions.empty(),
          "Survivor selection view missing");
  const auto bad =
      client.submit(Current(client).stamp,
                    ChooseCardsCommand{pending->request, {CardInstanceId{0}}});
  const auto rejected = ConsumeOne(client);
  CheckReceipt(rejected, bad, CommandState::Rejected);
  Require(!rejected.frame && Current(client).pendingChoice,
          "Invalid choice lost continuation");
  const auto choice = client.submit(
      Current(client).stamp,
      ChooseCardsCommand{pending->request,
                         {std::get<CardInstanceId>(pending->options.front())}});
  const auto resumed = ConsumeOne(client);
  CheckReceipt(resumed, play, CommandState::Resolved);
  CheckReceipt(resumed, choice, CommandState::Resolved);
  Require(!Current(client).pendingChoice &&
              Current(client).players[0].hand.size() == 5 &&
              Current(client).players[0].piles.discard == 2,
          "Survivor failed to resume and discard");
  CheckAuthority(run, client);
  Require(!local.cancel(BattleId{9999}) && local.cancel(battle) &&
              !local.cancel(battle),
          "Cancel identity/idempotency failed");
  const auto stopped = ConsumeOne(client);
  Require(stopped.stopped == BattleStopReason::RoomAborted && stopped.frame &&
              !stopped.frame->snapshot.outcome && stopped.frame->events.empty(),
          "Cancel fabricated game outcome or events");
  RequireLogicError(
      [&] { client.submit(Current(client).stamp, EndTurnCommand{}); },
      "Stopped command accepted");
  Require(local.start(battle, seed).error.has_value(), "Canceled ID reused");
  const BattleId retry{300};
  Require(local.start(retry, seed + 1).error.has_value() &&
              client.pollUpdates().empty(),
          "Cancel allowed a different seed or published a spurious update");
  const auto restarted = local.start(retry, seed);
  Require(
      !restarted.error && restarted.update.frame && !restarted.update.stopped,
      "Fresh retry failed");
  ConsumeOne(client);
  survivor = FindSurvivor(Current(client));
  Require(survivor.has_value(),
          "Same room/seed did not reproduce starting hand");
  play = client.submit(Current(client).stamp, PlayCardCommand{*survivor, {}});
  waiting = ConsumeOne(client);
  CheckReceipt(waiting, play, CommandState::WaitingForInput);
  Require(local.cancel(retry), "Cannot cancel pending choice");
  const auto interrupted = ConsumeOne(client);
  CheckReceipt(interrupted, play, CommandState::Interrupted);
  Require(interrupted.stopped == BattleStopReason::RoomAborted &&
              interrupted.frame && !interrupted.frame->snapshot.pendingChoice &&
              !interrupted.frame->snapshot.outcome &&
              interrupted.frame->events.empty(),
          "Actual interrupted frame missing");
  const auto& resources = run.Resources().Players().at(0);
  Require(resources.hp == 70 && resources.gold == 99 &&
              resources.deck.size() == initial_deck.size(),
          "Cancel mutated permanent resources");
  for (std::size_t i = 0; i < initial_deck.size(); ++i) {
    Require(resources.deck[i].definition == initial_deck[i].definition &&
                resources.deck[i].upgraded == initial_deck[i].upgraded,
            "Cancel changed permanent card");
  }
  Require(!local.finish(retry), "Canceled battle treated as finish");
  std::cout
      << "[PASS] Formal hunter: choice rejection/resume, real interruption, retry, no resource loss\n";
}

/***************************************************************************
  函数名称：CheckDefeatAndSeats
  功    能：校验单席位限制及真实失败只提交一次、不发奖励。
  输入参数：无。
  返 回 值：无。
  说    明：双人必须走房主网络适配，不允许两个本地客户端分配命令序号。
 ***************************************************************************/
void CheckDefeatAndSeats() {
  AdventureRun run({{kPlayer, kIroncladCharacter}}, Route(1, {RoomType::Boss}),
                   4);
  bool rejected = false;
  try {
    AdventureBattleClient bad(run, kOther);
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  Require(rejected, "Wrong local seat accepted");
  AdventureRun duo({{kPlayer, kIroncladCharacter}, {kOther, kSilentCharacter}},
                   Route(1, {RoomType::Boss}), 4);
  rejected = false;
  try {
    AdventureBattleClient bad(duo, kPlayer);
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  Require(rejected, "Duo run accepted by single client");
  AdventureBattleClient local(run, kPlayer);
  Require(run.Enter(0).has_value(), "Defeat room entry failed");
  const auto started = local.start(kFirst, 42);
  Require(!started.error && started.update.frame && !started.update.stopped,
          "Defeat start failed");
  EventSequence last = 0;
  CheckEvents(ConsumeOne(local), last);
  const auto end = PlayToEnd(run, local, false, last);
  Require(end.outcome == BattleOutcome::Defeat, "No-action warrior must lose");
  const auto settled = local.finish(kFirst);
  FirstPick rng;
  Require(settled && settled->outcome == BattleOutcome::Defeat &&
              !local.finish(kFirst) && run.Resources().Players()[0].hp == 0 &&
              !run.OpenCards(kFirst, kPlayer, rng) &&
              !run.AdvanceStage(Route(2, {RoomType::Monster})),
          "Defeat settlement/reward gate wrong");
  std::cout << "[PASS] Single-seat boundary and actual defeat settlement\n";
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行冒险战斗客户端相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  bool ok = true;
  const auto check = [&](const char* name, void (*test)()) {
    try {
      test();
    } catch (const std::exception& e) {
      std::cerr << "[FAIL] " << name << ": " << e.what() << '\n';
      ok = false;
    }
  };
  check("victory", CheckVictoryAndNextRoom);
  check("choice", CheckChoiceAndCancel);
  check("defeat", CheckDefeatAndSeats);
  return ok ? 0 : 1;
}
