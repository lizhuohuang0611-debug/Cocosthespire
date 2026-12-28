/***************************************************************************
  文件名称：AdventureRunOnlineTests.cpp
  功    能：验证冒险执行联机相关的行为和边界条件。
  调用关系：独立CTest目标cts_adventure_online_tests；真实TCP回环、真实内容。
  说    明：覆盖权威开战装配、访客断线后的入口恢复、新场次与原命令失效、真实终局写回和选牌奖励，以及v8药水同步；
            不创建第二份访客战斗。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/StatusIds.h"
#include "Network/AdventureRunHost.h"
#include "Network/OnlineBattleClient.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"
#include "Protocol/Codec.h"

namespace {
namespace battle = cts::battle;
namespace content = cts::content;
namespace network = cts::network;
namespace protocol = cts::protocol;

constexpr battle::PlayerId kHost{1};
constexpr battle::PlayerId kGuest{2};
constexpr protocol::RoomId kRoom{701};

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
  函数名称：MonsterRoute
  功    能：取得怪物路线。
  输入参数：无。
  返 回 值：本章地图及房间连接关系。
  说    明：供冒险执行联机相关用例使用。
 ***************************************************************************/
content::StageMap MonsterRoute() {
  content::StageMap map;
  map.stage = 1;
  map.boss = content::StageBoss::Taotie;
  map.nodes.push_back({1, 1, content::RoomType::Monster, {}});
  return map;
}

/***************************************************************************
  函数名称：MakeRun
  功    能：计算冒险会话对象中的构造执行。
  输入参数：无。
  返 回 值：由调用方独占的冒险会话对象。
  说    明：处理过程中调用 MonsterRoute、Require、run->Enter。
 ***************************************************************************/
std::unique_ptr<content::AdventureRun> MakeRun() {
  auto run = std::make_unique<content::AdventureRun>(
      std::vector<content::AdventureSeat>{
          {kHost, content::kIroncladCharacter},
          {kGuest, content::kIroncladCharacter}},
      MonsterRoute(), 20261220);
  Require(run->Enter(0).has_value(), "Cannot enter first monster room");
  return run;
}

/***************************************************************************
  类型名称：FirstPick
  功    能：组织首个选择的均匀索引。
  说    明：继承 battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
class FirstPick final : public battle::DecisionRandom {
 public:
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Require(count > 0, "Reward pool empty");
    return 0;
  }
};

/***************************************************************************
  函数名称：FindPlayer
  功    能：计算玩家视图中的查找玩家。
  输入参数：snapshot：已发布的战斗状态快照；player：玩家身份。
  返 回 值：玩家视图。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
battle::PlayerView FindPlayer(const battle::BattleSnapshot& snapshot,
                              battle::PlayerId player) {
  for (const auto& view : snapshot.players) {
    if (view.player == player) return view;
  }
  throw std::runtime_error("Missing player in snapshot");
}

/***************************************************************************
  函数名称：SameSnapshot
  功    能：比较两个快照是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：供冒险执行联机相关用例使用。
 ***************************************************************************/
bool SameSnapshot(const battle::BattleSnapshot& a,
                  const battle::BattleSnapshot& b) {
  return a.stamp.battle == b.stamp.battle &&
         a.stamp.version == b.stamp.version && a.stamp.round == b.stamp.round &&
         a.phase == b.phase && a.outcome == b.outcome &&
         a.pendingChoice.has_value() == b.pendingChoice.has_value() &&
         a.players.size() == b.players.size() &&
         a.enemies.size() == b.enemies.size() && a.lastEvent == b.lastEvent &&
         std::equal(a.players.begin(), a.players.end(), b.players.begin(),
                    [](const auto& first, const auto& second) {
                      return first.player == second.player &&
                             first.combatant.hp == second.combatant.hp &&
                             first.potions == second.potions &&
                             first.potionCapacity == second.potionCapacity;
                    });
}

// 旧协议即使携带合法加入数据，也应在分配席位前拒绝。
/***************************************************************************
  函数名称：CheckPreviousVersionJoinRejected
  功    能：验证上一版本加入被拒绝的行为。
  输入参数：host：房主。
  返 回 值：无。
  说    明：处理过程中调用 network::TcpSocket::Connect、host.Port、Require。
 ***************************************************************************/
void CheckPreviousVersionJoinRejected(network::HostSession& host) {
  constexpr auto previousVersion = protocol::kProtocolVersion - 1;
  std::string error;
  auto oldGuest =
      network::TcpSocket::Connect("127.0.0.1", host.Port(), 1000, &error);
  Require(oldGuest.IsValid(), "Cannot connect previous-version test guest");
  auto bytes = protocol::EncodeMessage(
      protocol::JoinRoomRequest{kRoom, true, "PreviousVersionGuest"});
  bytes[4] = static_cast<std::uint8_t>(previousVersion);
  bytes[5] = static_cast<std::uint8_t>(previousVersion >> 8);
  std::size_t written = 0;
  while (written < bytes.size()) {
    Require(oldGuest.WaitWritable(1000),
            "Cannot send previous-version join frame");
    const int sent =
        oldGuest.Send(bytes.data() + written, bytes.size() - written, nullptr);
    Require(sent > 0, "Cannot write previous-version join bytes");
    written += static_cast<std::size_t>(sent);
  }
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (host.LastError().empty() &&
         std::chrono::steady_clock::now() < deadline) {
    host.Poll();
    if (host.LastError().empty())
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  Require(host.LastError() == "unsupported protocol version" &&
              !host.GuestJoined() && host.CurrentRoom().players.size() == 1,
          "previous-version guest was not rejected before joining");
}

/***************************************************************************
  类型名称：OnlineRunPair
  功    能：保存联机执行配对相关的房主Api、房主、房主客户端。
  说    明：通过 ConnectGuest、Start、Synced 提供相关操作。
 ***************************************************************************/
class OnlineRunPair {
 public:
  /***************************************************************************
    函数名称：OnlineRunPair
    功    能：初始化 OnlineRunPair 对象，接收执行、检查原版本。
    输入参数：run：所属的冒险会话；checkOldVersion：是否检查原版本，默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 network::TcpSocket::Listen、Require、listener.IsValid。
   ***************************************************************************/
  explicit OnlineRunPair(content::AdventureRun& run,
                         bool checkOldVersion = false)
      : run_(run), hostApi_(run, protocol::RunId{1}) {
    std::string error;
    auto listener = network::TcpSocket::Listen("127.0.0.1", 0, 8, &error);
    Require(listener.IsValid(), "Loopback listener failed");
    host_ = std::make_unique<network::HostSession>(
        std::move(listener), kRoom, "Host",
        std::make_unique<network::AdventureRunBattleCore>(run_));
    hostClient_ = std::make_unique<network::HostBattleClient>(*host_);
    if (checkOldVersion) CheckPreviousVersionJoinRejected(*host_);
    ConnectGuest("Guest");
  }

  /***************************************************************************
    函数名称：ConnectGuest
    功    能：连接访客。
    输入参数：name：标识对象的名称。
    返 回 值：无。
    说    明：处理过程中调用 host_->Port、guest_->SetCredential、Require。
   ***************************************************************************/
  void ConnectGuest(const std::string& name) {
    guest_ = std::make_unique<network::GuestBattleClient>(
        "127.0.0.1", host_->Port(), kRoom, name);
    const bool reconnecting = !guestCredential_.empty();
    guest_->SetCredential(guestCredential_);
    Require(guest_->Valid() && guest_->StartJoin(),
            "Guest connection/join failed");
    Pump([&] { return guest_->JoinAccepted() || !guest_->Connected(); });
    Require(host_->GuestJoined() && guest_->JoinAccepted(),
            "Guest join rejected");
    Require(guest_->JoinResumed() == reconnecting,
            "Unexpected guest seat recovery");
    if (!reconnecting) {
      guestCredential_ = guest_->IssuedCredential();
      Require(!guestCredential_.empty(), "Missing guest reconnect credential");
    }
    Require(guest_->SendReady(true), "Guest ready failed");
    Require(hostClient_->SetLocalReady(true), "Host ready failed");
    Pump([&] {
      const auto room = host_->CurrentRoom();
      return room.players.size() == 2 && room.players[0].ready &&
             room.players[1].ready;
    });
  }

  /***************************************************************************
    函数名称：Start
    功    能：开始。
    输入参数：battle：战斗场次；seed：用于复现随机序列的种子。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 hostApi_.StartRoomBattle、Pump、Require。
   ***************************************************************************/
  bool Start(protocol::BattleId battle, std::uint64_t seed) {
    if (!hostApi_.StartRoomBattle(*host_, battle, seed)) return false;
    Pump([&] { return Synced(network::ToBattle(battle)); });
    Require(
        SameSnapshot(*hostClient_->latestSnapshot(), *guest_->latestSnapshot()),
        "Host and guest snapshots differ after start");
    return true;
  }

  /***************************************************************************
    函数名称：Synced
    功    能：已同步。
    输入参数：battle：战斗场次。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 hostClient_->latestSnapshot、guest_->latestSnapshot、SameSnapshot。
   ***************************************************************************/
  bool Synced(battle::BattleId battle) const {
    const auto a = hostClient_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    return a && b && a->stamp.battle == battle && b->stamp.battle == battle &&
           a->stamp.version == b->stamp.version && SameSnapshot(*a, *b);
  }

  /***************************************************************************
    函数名称：Snapshot
    功    能：获取测试中的状态快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：处理过程中调用 hostClient_->latestSnapshot、guest_->latestSnapshot、Require。
   ***************************************************************************/
  battle::BattleSnapshot Snapshot() const {
    const auto a = hostClient_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    Require(a && b && SameSnapshot(*a, *b), "Snapshots not synchronized");
    return *a;
  }

  /***************************************************************************
    函数名称：Pump
    功    能：推进测试连接的消息收发。
    输入参数：done：是否已经完成。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  template <typename Predicate>
  void Pump(Predicate done) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      hostClient_->Poll();
      if (guest_) guest_->Poll();
      for (auto& update : hostClient_->pollUpdates())
        hostUpdates_.push_back(std::move(update));
      if (guest_) {
        for (auto& update : guest_->pollUpdates())
          guestUpdates_.push_back(std::move(update));
      }
      if (done()) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    std::cerr << "Host: " << host_->LastError();
    if (guest_) std::cerr << " Guest: " << guest_->LastError();
    std::cerr << '\n';
    throw std::runtime_error("Timed out waiting for TCP synchronization");
  }

  /***************************************************************************
    函数名称：Submit
    功    能：提交。
    输入参数：player：玩家身份；stamp：观察到的战斗标记；command：待提交的战斗操作。
    返 回 值：true。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  bool Submit(battle::PlayerId player, battle::BattleViewStamp stamp,
              battle::BattleCommand command) {
    const auto before = Snapshot();
    const auto id = player == kHost
                        ? hostClient_->submit(stamp, std::move(command))
                        : guest_->submit(stamp, std::move(command));
    Require(id != battle::CommandId{0}, "Submit rejected locally");
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      hostClient_->Poll();
      guest_->Poll();
      for (auto& update : hostClient_->pollUpdates())
        hostUpdates_.push_back(std::move(update));
      for (auto& update : guest_->pollUpdates())
        guestUpdates_.push_back(std::move(update));
      const auto now = hostClient_->latestSnapshot();
      const auto other = guest_->latestSnapshot();
      if (now && other && now->stamp.battle == before.stamp.battle &&
          now->stamp.version > before.stamp.version &&
          other->stamp.version == now->stamp.version &&
          now->stamp.battle == other->stamp.battle) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("Timed out waiting for command result");
  }

  /***************************************************************************
    函数名称：FinishBattle
    功    能：结束战斗。
    输入参数：无。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void FinishBattle() {
    for (int step = 0; step < 400; ++step) {
      const auto snap = Snapshot();
      if (snap.outcome.has_value()) return;
      const bool hostReady = FindPlayer(snap, kHost).ready;
      const bool guestReady = FindPlayer(snap, kGuest).ready;
      if (hostReady && guestReady)
        throw std::runtime_error("Both ready without advancing");
      const battle::PlayerId actor = !hostReady ? kHost : kGuest;
      const auto player = FindPlayer(snap, actor);
      const auto enemy = std::find_if(
          snap.enemies.begin(), snap.enemies.end(),
          [](const auto& value) { return value.combatant.hp > 0; });
      Require(enemy != snap.enemies.end(), "No living enemy before terminal");
      battle::BattleCommand command = battle::EndTurnCommand{};
      for (const auto& card : player.hand) {
        const auto* info = content::FindCardInfo(card.definition);
        if (info != nullptr && info->kind == content::CardKind::Attack &&
            card.energyCost <= player.energy) {
          command = battle::PlayCardCommand{card.id, {enemy->combatant.id}};
          break;
        }
      }
      Require(Submit(actor, snap.stamp, std::move(command)),
              "Battle command failed");
    }
    throw std::runtime_error("Battle exceeded step budget");
  }

  content::AdventureRun& run_;
  network::AdventureRunHost hostApi_;
  std::unique_ptr<network::HostSession> host_;
  std::unique_ptr<network::HostBattleClient> hostClient_;
  std::unique_ptr<network::GuestBattleClient> guest_;
  std::string guestCredential_;
  std::vector<battle::BattleUpdate> hostUpdates_;
  std::vector<battle::BattleUpdate> guestUpdates_;
};

/***************************************************************************
  函数名称：CheckAuthorityRestoreAndStaleCommands
  功    能：验证权威恢复与过期命令的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeRun、run.Checkpoint、Require。
 ***************************************************************************/
void CheckAuthorityRestoreAndStaleCommands() {
  auto ownedRun = MakeRun();
  auto& run = *ownedRun;
  const auto entry = run.Checkpoint();
  Require(entry.has_value(), "Missing room entry checkpoint");
  const auto entryDeck = run.Resources().Players().at(0).deck;
  const int entryGold = run.Resources().Players().at(0).gold;
  OnlineRunPair pair(run);
  Require(pair.Start(protocol::BattleId{100}, 777),
          "AdventureRun start failed");
  const auto setup = run.StartedSetup();
  Require(setup.has_value() && setup->battle == battle::BattleId{100} &&
              setup->seed == 777 && setup->players.size() == 2 &&
              setup->players[0].permanentDeck.size() == entryDeck.size() &&
              !setup->encounter.empty(),
          "AdventureRun did not assemble authoritative setup");
  const auto guestSetup = pair.guest_->Session()->CurrentSetup();
  auto expectedGuestSetup = network::ToProtocol(*setup);
  expectedGuestSetup.seed = 0;
  expectedGuestSetup.players[0].permanentDeck.clear();
  Require(
      guestSetup.has_value() &&
          protocol::EncodeMessage(protocol::StartBattleMessage{*guestSetup}) ==
              protocol::EncodeMessage(
                  protocol::StartBattleMessage{expectedGuestSetup}),
      "Guest did not receive the seat-scoped AdventureRun setup");
  const auto checkGuestPiles = [&](protocol::BattleId battleId) {
    const auto wire = pair.guest_->Session()->LatestSnapshot();
    Require(wire && wire->stamp.battle == battleId && wire->privatePiles &&
                wire->privatePiles->owner == network::ToProtocol(kGuest),
            "Guest did not receive its private piles for the active battle");
    const auto compare = [&](battle::CardZone zone, const auto& faces) {
      const auto expected = run.PileCards(kGuest, zone);
      Require(std::equal(faces.begin(), faces.end(), expected.begin(),
                         expected.end(),
                         [](const auto& face, const auto& card) {
                           return face.definition ==
                                      network::ToProtocol(card.definition) &&
                                  face.upgraded == card.upgraded;
                         }),
              "Guest pile does not match its sorted authoritative card faces");
    };
    compare(battle::CardZone::Draw, wire->privatePiles->draw);
    compare(battle::CardZone::Discard, wire->privatePiles->discard);
    compare(battle::CardZone::Exhaust, wire->privatePiles->exhaust);
  };
  checkGuestPiles(protocol::BattleId{100});
  auto snap = pair.Snapshot();
  Require(snap.players.size() == 2 &&
              FindPlayer(snap, kHost).hand.size() == 5 &&
              FindPlayer(snap, kGuest).hand.size() == 5 &&
              snap.stamp.battle == battle::BattleId{100},
          "AdventureRun snapshot not synchronized");
  const auto guestHand = FindPlayer(snap, kGuest).hand;
  const auto defend = content::CardId(content::CardPool::Ironclad, 2);
  const auto strike = content::CardId(content::CardPool::Ironclad, 1);
  const auto played =
      std::find_if(guestHand.begin(), guestHand.end(), [&](const auto& card) {
        return card.definition == defend || card.definition == strike;
      });
  Require(played != guestHand.end(), "Fixture lacks a playable starter card");
  std::vector<battle::EntityId> targets;
  if (played->definition == strike)
    targets.push_back(snap.enemies.at(0).combatant.id);
  Require(pair.Submit(kGuest, snap.stamp,
                      battle::PlayCardCommand{played->id, targets}),
          "Guest could not discard a real played card");
  Require(!run.PileCards(kGuest, battle::CardZone::Discard).empty() &&
              run.PileCards(kHost, battle::CardZone::Discard).empty(),
          "Fixture did not produce distinct seat piles");
  checkGuestPiles(protocol::BattleId{100});
  snap = pair.Snapshot();
  const auto oldStamp = snap.stamp;
  Require(pair.Submit(kHost, snap.stamp, battle::EndTurnCommand{}),
          "Host end turn failed");
  snap = pair.Snapshot();
  Require(
      FindPlayer(snap, kHost).ready && snap.stamp.version > oldStamp.version,
      "Battle did not advance before disconnect");
  const auto beforeDisconnect = snap;
  pair.guest_.reset();
  pair.Pump([&] {
    return !pair.host_->BattleRunning() &&
           pair.host_->PendingRestoredBattle() == protocol::BattleId{101};
  });
  Require(!run.StartedSetup().has_value(),
          "Canceled battle leaked started setup");
  Require(run.Resources().Players().at(0).deck.size() == entryDeck.size() &&
              run.Resources().Players().at(0).gold == entryGold,
          "Disconnect restore mutated permanent resources");
  bool sawStopped = false;
  for (const auto& update : pair.hostUpdates_) {
    if (update.stopped.has_value() &&
        *update.stopped == battle::BattleStopReason::RoomAborted) {
      sawStopped = true;
    }
  }
  Require(sawStopped, "Disconnect did not report real RoomAborted stop");
  pair.ConnectGuest("GuestAgain");
  pair.Pump([&] { return pair.Synced(battle::BattleId{101}); });
  checkGuestPiles(protocol::BattleId{101});
  const auto fresh = pair.Snapshot();
  Require(fresh.stamp.battle == battle::BattleId{101} &&
              fresh.stamp.version == 1 && fresh.stamp.round == 1 &&
              !fresh.outcome && FindPlayer(fresh, kHost).hand.size() == 5 &&
              FindPlayer(fresh, kGuest).hand.size() == 5,
          "Fresh battle did not restore room entry state");
  const auto freshSetup = pair.guest_->Session()->CurrentSetup();
  Require(freshSetup.has_value() &&
              freshSetup->battle == protocol::BattleId{101} &&
              freshSetup->seed == 0 && freshSetup->players.size() == 2 &&
              freshSetup->players[0].permanentDeck.empty() &&
              std::equal(freshSetup->players[1].permanentDeck.begin(),
                         freshSetup->players[1].permanentDeck.end(),
                         expectedGuestSetup.players[1].permanentDeck.begin(),
                         expectedGuestSetup.players[1].permanentDeck.end(),
                         [](const auto& a, const auto& b) {
                           return a.definition == b.definition &&
                                  a.upgraded == b.upgraded;
                         }),
          "Guest did not receive the restored setup scoped to its seat");
  Require(beforeDisconnect.outcome == std::nullopt, "Precondition mismatch");

  // 旧场次命令必须失败，且不推进新场次版本。
  pair.hostUpdates_.clear();
  const auto staleId =
      pair.hostClient_->submit(oldStamp, battle::EndTurnCommand{});
  Require(staleId != battle::CommandId{0}, "Stale command not sent");
  pair.Pump([&] {
    for (const auto& update : pair.hostUpdates_) {
      for (const auto& result : update.results) {
        if (result.key.id == staleId &&
            result.state == battle::CommandState::Rejected &&
            result.error == battle::CommandError::WrongBattle) {
          return true;
        }
      }
    }
    return false;
  });
  Require(pair.Snapshot().stamp.version == 1,
          "Stale command changed restored battle");
  // 新场次使用全新命令序号，EndTurn 可正常推进。
  Require(pair.Submit(kHost, pair.Snapshot().stamp, battle::EndTurnCommand{}),
          "Valid command after restore failed");
  Require(pair.Snapshot().stamp.version == 2 &&
              FindPlayer(pair.Snapshot(), kHost).ready,
          "Restored battle did not accept valid command");
  std::cout
      << "[PASS] AdventureRun host: authoritative setup, disconnect restore and stale command\n";
}

/***************************************************************************
  函数名称：CheckPotionsOverTcp
  功    能：验证药水结束TCP的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::StarterDeck、MonsterRoute、take。
 ***************************************************************************/
void CheckPotionsOverTcp() {
  using content::PotionId;
  constexpr auto blood =
      static_cast<battle::PotionDefinitionId>(PotionId::BloodPotion);
  constexpr auto block =
      static_cast<battle::PotionDefinitionId>(PotionId::BlockPotion);
  const auto deck = content::StarterDeck(content::CardPool::Ironclad);
  content::AncientResult hostStart{content::ancient::C01, deck, 80, 80};
  content::AncientResult guestStart{content::ancient::C08, deck, 50, 80};
  hostStart.potionRequest = content::Rarity::Common;
  guestStart.potionRequest = content::Rarity::Common;
  guestStart.extraPotionSlots = 1;
  content::AdventureRun run({{kHost, content::kIroncladCharacter, hostStart},
                             {kGuest, content::kIroncladCharacter, guestStart}},
                            MonsterRoute(), 20261220);
  const auto take = [&](battle::PlayerId player, PotionId potion) {
    Require(run.OfferPotion(player, potion) && run.ResolvePotion(player, true),
            "Cannot seed battle potion through official rewards");
  };
  take(kHost, PotionId::BloodPotion);
  take(kGuest, PotionId::BlockPotion);
  take(kGuest, PotionId::BloodPotion);  // C08 在进入地图时发放一瓶普通药水。
  Require(run.Enter(0).has_value(), "Cannot enter potion test battle room");

  OnlineRunPair pair(run, true);
  Require(pair.Start(protocol::BattleId{400}, 777),
          "Potion test battle failed to start");
  const auto initial = pair.Snapshot();
  const auto host = FindPlayer(initial, kHost);
  const auto guest = FindPlayer(initial, kGuest);
  Require(
      host.potions == std::vector{blood} && host.potionCapacity == 3 &&
          guest.potions == std::vector{block, blood} &&
          guest.potionCapacity == 4 && guest.combatant.hp == 50,
      "v8 opening frame did not publish each seat's ordered inventory and capacity");

  const auto sequence = pair.guest_->Session()->NextClientSequence();
  Require(
      pair.guest_->submit(initial.stamp, battle::UsePotionCommand{blood, {}}) ==
              battle::CommandId{0} &&
          pair.guest_->Session()->NextClientSequence() == sequence &&
          pair.guest_->Connected(),
      "Slotless use potion should not send a command or advance the guest sequence");

  const auto receipts = [&](battle::CommandId id) {
    std::vector<battle::CommandResult> found;
    for (const auto& update : pair.guestUpdates_) {
      for (const auto& result : update.results) {
        if (result.key.id == id) found.push_back(result);
      }
    }
    return found;
  };
  const auto invalid = pair.guest_->submit(
      initial.stamp, battle::UsePotionCommand{blood, {}, 0});
  Require(invalid == battle::CommandId{1},
          "Slotless use potion consumed a guest command ID");
  pair.Pump([&] { return !receipts(invalid).empty(); });
  const auto refusal = receipts(invalid).front();
  Require(refusal.state == battle::CommandState::Rejected &&
              refusal.error == battle::CommandError::InvalidChoice &&
              SameSnapshot(pair.Snapshot(), initial),
          "Mismatched slot mutated the authoritative snapshot");

  const auto wrongTarget = pair.guest_->submit(
      initial.stamp, battle::UsePotionCommand{
                         blood, {initial.enemies.front().combatant.id}, 1});
  Require(wrongTarget != battle::CommandId{0},
          "Invalid target must reach the authoritative core");
  pair.Pump([&] { return !receipts(wrongTarget).empty(); });
  const auto targetRefusal = receipts(wrongTarget).front();
  Require(targetRefusal.state == battle::CommandState::Rejected &&
              targetRefusal.error == battle::CommandError::InvalidTarget &&
              pair.host_->BattleRunning() &&
              SameSnapshot(pair.Snapshot(), initial),
          "Invalid potion target stopped or mutated the authoritative battle");

  pair.hostUpdates_.clear();
  pair.guestUpdates_.clear();
  const auto id = pair.guest_->submit(initial.stamp,
                                      battle::UsePotionCommand{blood, {}, 1});
  Require(id != battle::CommandId{0} &&
              pair.guest_->Resend(network::ToProtocol(id)),
          "Could not submit and resend the guest's selected potion slot");
  pair.Pump([&] {
    return pair.Synced(initial.stamp.battle) && receipts(id).size() == 2;
  });
  for (const auto& result : receipts(id)) {
    Require(result.state == battle::CommandState::Resolved &&
                result.key.player == kGuest &&
                result.version == initial.stamp.version + 1,
            "Potion resend did not return the original resolved receipt");
  }
  const auto after = pair.Snapshot();
  const auto remaining = FindPlayer(after, kGuest);
  Require(
      after.stamp.version == initial.stamp.version + 1 &&
          remaining.potions == std::vector{block} &&
          remaining.potionCapacity == guest.potionCapacity &&
          remaining.combatant.hp == 66 &&
          FindPlayer(after, kHost).potions == host.potions &&
          SameSnapshot(after, run.Snapshot()),
      "Potion slot and healing were not applied once and published to both seats");
  Require(run.Resources().Assets(kGuest)->potions.held() ==
              std::vector{PotionId::BlockPotion, PotionId::BloodPotion},
          "Unfinished TCP battle wrote through to permanent inventory");

  pair.guest_.reset();
  pair.Pump([&] {
    return pair.host_->PendingRestoredBattle() == protocol::BattleId{401};
  });
  pair.ConnectGuest("GuestAfterPotion");
  pair.Pump([&] { return pair.Synced(battle::BattleId{401}); });
  const auto fresh = pair.Snapshot();
  Require(
      fresh.stamp.version == 1 &&
          FindPlayer(fresh, kGuest).potions == guest.potions &&
          FindPlayer(fresh, kGuest).potionCapacity == guest.potionCapacity &&
          FindPlayer(fresh, kGuest).combatant.hp == guest.combatant.hp &&
          FindPlayer(fresh, kHost).potions == host.potions,
      "Reopened v8 battle did not restore the full entrance inventory and HP");
  Require(
      pair.Submit(kGuest, fresh.stamp, battle::UsePotionCommand{blood, {}, 1}),
      "Could not use restored potion in the reopened battle");
  pair.FinishBattle();
  Require(
      pair.hostApi_.Finish().has_value() && !pair.hostApi_.Finish() &&
          run.Resources().Assets(kGuest)->potions.held() ==
              std::vector{PotionId::BlockPotion} &&
          run.Resources().Assets(kHost)->potions.held() ==
              std::vector{PotionId::BloodPotion},
      "Finishing the reopened battle did not commit only the user's spent potion");
  std::cout
      << "[PASS] AdventureRun host: previous-version rejected, potion authority, restore and settlement\n";
}

/***************************************************************************
  函数名称：CheckTerminalFinishAndRewards
  功    能：验证终局结束与奖励的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeRun、run.Resources、Require。
 ***************************************************************************/
void CheckTerminalFinishAndRewards() {
  auto ownedRun = MakeRun();
  auto& run = *ownedRun;
  const int initialGold = run.Resources().Players().at(0).gold;
  OnlineRunPair pair(run);
  Require(pair.Start(protocol::BattleId{200}, 999),
          "Second AdventureRun start failed");
  pair.FinishBattle();
  const auto end = pair.Snapshot();
  Require(end.outcome == battle::BattleOutcome::Victory,
          "Official duo battle should be victory");
  const auto settled = pair.hostApi_.Finish();
  Require(settled.has_value() &&
              settled->outcome == battle::BattleOutcome::Victory &&
              !pair.hostApi_.Finish(),
          "Finish did not settle exactly once");
  const auto afterFinish = run.Resources().Players();
  Require(afterFinish.size() == 2 && afterFinish[0].gold > initialGold,
          "Permanent victory loot not written back");
  FirstPick rng;
  for (const battle::PlayerId player : {kHost, kGuest}) {
    const std::size_t before =
        run.Resources().Players().at(player == kHost ? 0 : 1).deck.size();
    const auto offer = pair.hostApi_.OpenCards(
        protocol::BattleId{200}, network::ToProtocol(player), rng);
    Require(offer.has_value() && !offer->choices.empty(),
            "Missing formal reward offer");
    Require(pair.hostApi_.ChooseCard(protocol::BattleId{200},
                                     network::ToProtocol(player), 0) &&
                !pair.hostApi_.ChooseCard(protocol::BattleId{200},
                                          network::ToProtocol(player), 0),
            "Reward choice not exactly once");
    Require(run.Resources().Players().at(player == kHost ? 0 : 1).deck.size() ==
                before + 1,
            "Chosen reward missing from permanent deck");
  }
  Require(run.Checkpoint().has_value() && run.Checkpoint()->battleCleared,
          "Battle not marked cleared after rewards");
  std::cout
      << "[PASS] AdventureRun host: real terminal settlement and both seats rewards\n";
}

/***************************************************************************
  函数名称：CheckThiefAfterReconnect
  功    能：验证偷取者之后重连的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MonsterRoute、Require、encounters.Enter。
 ***************************************************************************/
void CheckThiefAfterReconnect() {
  auto map = MonsterRoute();
  map.stage = 2;
  map.boss = content::StageBoss::Giant;
  std::uint64_t seed = 0;
  for (;; ++seed) {
    Require(seed < 128, "Cannot find W08 for TCP integration");
    content::StageEncounters encounters(map, seed);
    const auto room = encounters.Enter(0);
    if (room && room->encounter && room->encounter->group == 4) break;
  }
  const auto heavy = content::CardId(content::CardPool::Ironclad, 202);
  content::AncientResult host{content::ancient::C01, {{heavy, true}}, 80, 80};
  auto guest = host;
  guest.goldBonus =
      4 -
      *content::FindCharacterInfo(content::kIroncladCharacter)->startingGold;
  content::AdventureRun run({{kHost, content::kIroncladCharacter, host},
                             {kGuest, content::kIroncladCharacter, guest}},
                            map, seed, {}, {15, 15, 35, 35, 0});
  Require(run.Enter(0).has_value(), "Cannot enter W08");
  const int hostGold = run.Resources().Players().at(0).gold;
  OnlineRunPair pair(run);
  const auto letThiefEscape = [&] {
    for (unsigned round = 1; round <= 3; ++round) {
      for (const auto player : {kHost, kGuest}) {
        const auto snapshot = pair.Snapshot();
        Require(
            snapshot.stamp.round == round &&
                pair.Submit(player, snapshot.stamp, battle::EndTurnCommand{}),
            "Cannot advance W08 through escape");
      }
    }
    const auto snapshot = pair.Snapshot();
    const auto guestSnapshot = pair.guest_->latestSnapshot();
    const auto escaped = [](const battle::EnemyView& enemy) {
      return enemy.combatant.hp == 0 &&
             std::any_of(enemy.combatant.statuses.begin(),
                         enemy.combatant.statuses.end(),
                         [](const auto& status) {
                           return status.type == battle::kEscapedViewStatus;
                         });
    };
    Require(
        snapshot.stamp.round == 4 && escaped(snapshot.enemies.front()) &&
            !snapshot.outcome && guestSnapshot &&
            escaped(guestSnapshot->enemies.front()) &&
            run.Resources().Players().at(0).gold == hostGold &&
            run.Resources().Players().at(1).gold == 4,
        "Escape did not synchronize or permanent coins changed before settlement");
  };
  Require(pair.Start(protocol::BattleId{300}, 99), "W08 did not start online");
  auto privateSetup = *run.StartedSetup();
  const auto guestSetup = pair.guest_->Session()->CurrentSetup();
  Require(guestSetup && privateSetup.players.at(0).gold == hostGold &&
              privateSetup.players.at(1).gold == 4,
          "W08 wallet was not seeded on the host");
  privateSetup.players.at(0).gold = 0;
  privateSetup.players.at(1).gold = 0;
  privateSetup.seed = 0;
  privateSetup.players.at(0).permanentDeck.clear();
  Require(
      protocol::EncodeMessage(protocol::StartBattleMessage{*guestSetup}) ==
          protocol::EncodeMessage(
              protocol::StartBattleMessage{network::ToProtocol(privateSetup)}),
      "W08 exposed wallet balances, seed, or the host deck in the guest setup");
  letThiefEscape();
  pair.guest_.reset();
  pair.Pump([&] {
    return !pair.host_->BattleRunning() &&
           pair.host_->PendingRestoredBattle() == protocol::BattleId{301};
  });
  Require(!pair.hostApi_.Finish() &&
              run.Resources().Players().at(0).gold == hostGold &&
              run.Resources().Players().at(1).gold == 4,
          "Disconnect settled an unfinished W08 battle");
  pair.ConnectGuest("GuestAfterTheft");
  pair.Pump([&] { return pair.Synced(battle::BattleId{301}); });
  Require(pair.Snapshot().enemies.front().combatant.hp > 0,
          "W08 retry carried over the escaped thief");
  letThiefEscape();
  pair.FinishBattle();
  const auto settled = pair.hostApi_.Finish();
  // 两次撕咬偷窃均针对两个存活席位。房主足够支付两次，访客在固定奖励 15 金币到账前只有 4 金币可扣。
  Require(
      settled && settled->outcome == battle::BattleOutcome::Victory &&
          !pair.hostApi_.Finish() &&
          run.Resources().Players().at(0).gold == hostGold - 2 * 15 + 15 &&
          run.Resources().Players().at(1).gold == 15,
      "Authoritative retry did not apply each seat's actual loss exactly once, before normal loot");
  std::cout
      << "[PASS] AdventureRun host: W08 escape, disconnect restore and one-time settlement\n";
}

/***************************************************************************
  函数名称：SameMap
  功    能：比较两个地图是否一致。
  输入参数：map：当前章节地图；expected：预期结果。
  返 回 值：匹配时为 true，否则为 false。
  说    明：处理过程中调用 protocol::EncodeMessage。
 ***************************************************************************/
bool SameMap(const std::optional<protocol::BattleMapView>& map,
             const protocol::BattleMapView& expected) {
  return map &&
         protocol::EncodeMessage(protocol::StartBattleMessage{{}, *map}) ==
             protocol::EncodeMessage(
                 protocol::StartBattleMessage{{}, expected});
}

/***************************************************************************
  函数名称：CheckBattleMapOverTcp
  功    能：验证战斗地图结束TCP的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、network::ProjectBattleMap、candidate->Enter。
 ***************************************************************************/
void CheckBattleMapOverTcp() {
  // 查找能将预设事件节点揭示为真实怪物战斗的种子。
  std::unique_ptr<content::AdventureRun> run;
  for (std::uint64_t seed = 0; seed < 256 && !run; ++seed) {
    content::StageMap map;
    map.stage = 2;
    map.boss = content::StageBoss::Medusa;
    map.nodes = {{5, 1, content::RoomType::Shop, {2, 3}},
                 {2, 1, content::RoomType::Monster, {2}},
                 {3, 2, content::RoomType::Event, {4}},
                 {5, 2, content::RoomType::Event, {4}},
                 {4, 3, content::RoomType::Boss, {}}};
    auto candidate = std::make_unique<content::AdventureRun>(
        std::vector<content::AdventureSeat>{
            {kHost, content::kIroncladCharacter},
            {kGuest, content::kIroncladCharacter}},
        std::move(map), seed);
    Require(!network::ProjectBattleMap(*candidate),
            "Map projected without a current room");
    Require(candidate->Enter(0).has_value(), "Cannot enter branch start");
    const auto room = candidate->Enter(3);
    if (room && room->type == content::RoomType::Monster)
      run = std::move(candidate);
  }
  Require(run != nullptr, "Cannot find revealed monster event");

  // 坐标从 1 开始，边和当前位置使用节点下标，只标记实际访问。
  using protocol::RoomType;
  const protocol::BattleMapView expected{
      2,
      3,
      {{1, 5, RoomType::Shop, true, {2, 3}},
       {1, 2, RoomType::Monster, false, {2}},
       {2, 3, RoomType::Event, false, {4}},
       {2, 5, RoomType::Event, true, {4}},  // 揭示为怪物，仍绘制为事件。
       {3, 4, RoomType::Boss, false, {}}}};
  Require(SameMap(network::ProjectBattleMap(*run), expected),
          "Wrong authoritative map projection");
  const network::AdventureRunBattleCore reader(*run);
  Require(!reader.StartedMap(), "Started map exists before battle");

  OnlineRunPair pair(*run);
  Require(!pair.guest_->Session()->CurrentBattleMap(),
          "Guest has map before battle");
  Require(pair.Start(protocol::BattleId{400}, 4242),
          "Mapped battle did not start");
  Require(SameMap(reader.StartedMap(), expected) &&
              SameMap(pair.guest_->Session()->CurrentBattleMap(), expected),
          "TCP start did not deliver authoritative map");

  const auto checkpoint = run->Checkpoint();
  Require(checkpoint.has_value(), "Missing mapped checkpoint");
  const content::AdventureRun recovered(*checkpoint);
  Require(SameMap(network::ProjectBattleMap(recovered), expected),
          "Checkpoint recovery changed map history");

  pair.guest_.reset();
  pair.Pump([&] {
    return !pair.host_->BattleRunning() &&
           pair.host_->PendingRestoredBattle() == protocol::BattleId{401};
  });
  Require(!reader.StartedMap(), "Canceled battle leaked a started map");
  pair.ConnectGuest("GuestMapAgain");
  pair.Pump([&] { return pair.Synced(battle::BattleId{401}); });
  Require(pair.guest_->Session()->CurrentSetup()->battle ==
                  protocol::BattleId{401} &&
              SameMap(pair.guest_->Session()->CurrentBattleMap(), expected),
          "Reconnect did not deliver recovered map");

  pair.host_->Close();
  pair.Pump([&] { return !pair.guest_->Connected(); });
  Require(!pair.guest_->Session()->CurrentBattleMap(),
          "Closed connection retained battle map");
  std::cout
      << "[PASS] AdventureRun host: battle map TCP delivery, reconnect and recovery\n";
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行冒险执行联机相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  bool ok = true;
  try {
    CheckBattleMapOverTcp();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] AdventureRun battle map: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckAuthorityRestoreAndStaleCommands();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] AdventureRun restore: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckPotionsOverTcp();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] AdventureRun potions: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckTerminalFinishAndRewards();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] AdventureRun terminal: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckThiefAfterReconnect();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] AdventureRun W08: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
