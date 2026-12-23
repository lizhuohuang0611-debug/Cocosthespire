/***************************************************************************
  文件名称：OnlineLobbyTests.cpp
  功    能：验证联机大厅控制器的房间发现、点击加入、准备状态和手动直连兜底。
  调用关系：独立 CTest 目标 cts_online_lobby_tests；仅本机回环真实 TCP/UDP。
  说    明：使用临时 UDP 发现端口，避免与本机其他测试或真实房间冲突。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include <map>
#include <set>
#include <vector>

#include "Battle/Systems/EnemyReactions.h"
#include "Common/BattleFacadeAdapter.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/Relics/AncientRelics.h"
#include "Integration/OnlineBattleView.h"
#include "Network/OnlineAdventure.h"
#include "Network/OnlineLobby.h"

namespace {
namespace network = cts::network;
namespace protocol = cts::protocol;

void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

template <typename Predicate>
void Pump(network::OnlineLobby& host, network::OnlineLobby& guest, Predicate done,
          bool refresh = false) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  int tick = 0;
  do {
    host.Poll();
    guest.Poll();
    if (refresh && tick % 5 == 0) guest.RefreshRooms();
    if (done()) return;
    ++tick;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  throw std::runtime_error("Timed out waiting for lobby state: host=" +
                           host.LastError() + " guest=" + guest.LastError());
}

network::RoomDiscoveryConfig HostConfig() {
  network::RoomDiscoveryConfig config;
  config.discoveryPort = 0;
  config.queryInterval = std::chrono::milliseconds(50);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(4000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  return config;
}

network::RoomDiscoveryConfig GuestConfig(std::uint16_t discoveryPort) {
  network::RoomDiscoveryConfig config;
  config.discoveryPort = discoveryPort;
  config.queryTargets = {"127.0.0.1"};
  config.queryInterval = std::chrono::milliseconds(50);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(4000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  return config;
}

void CheckDiscoveryJoinAndReady() {
  network::OnlineLobby host;
  Require(host.StartHost("测试房间", "房主", nullptr, protocol::RoomId{8888}, HostConfig()),
          "Host failed to start");
  Require(host.Hosting() && host.HostRoomId() == protocol::RoomId{8888} &&
              host.HostTcpPort() != 0 && host.HostDiscoveryPort() != 0,
          "Host ports or room identity invalid");
  network::OnlineLobby guest;
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Guest discovery failed to start");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  const auto rooms = guest.Rooms();
  Require(rooms.size() == 1 && rooms[0].room == protocol::RoomId{8888} &&
              rooms[0].roomName == "测试房间" && rooms[0].hostName == "房主" &&
              rooms[0].hostAddress == "127.0.0.1" &&
              rooms[0].tcpPort == host.HostTcpPort() && rooms[0].playerCount == 1 &&
              rooms[0].joinable, "Discovered room fields invalid");
  Require(guest.JoinRoom(rooms[0]), "Click join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.HostRoomState().players.size() == 2, "Host did not register guest");
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Ready request failed");
  Pump(host, guest, [&] { return host.BothReady() && guest.GuestRoomState().has_value() &&
                                 guest.GuestRoomState()->players.size() == 2 &&
                                 guest.GuestRoomState()->players[0].ready &&
                                 guest.GuestRoomState()->players[1].ready; });
  host.StopHost();
  size_t polls = 0;
  while (guest.GuestConnected() && polls < 200) {
    guest.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ++polls;
  }
  guest.Poll();
  Require(!guest.GuestConnected() && !guest.LastError().empty(),
          "Guest did not report host shutdown");
  std::cout << "[PASS] OnlineLobby: discovery, join, both ready and host shutdown\n";
}

void CheckDirectJoinAndRejections() {
  network::OnlineLobby host;
  Require(host.StartHost("直连房间", "房主二", nullptr, protocol::RoomId{9999}, HostConfig()),
          "Second host failed to start");
  network::OnlineLobby guest;
  Require(!guest.JoinDirect("", 0, protocol::RoomId{9999}) && !guest.LastError().empty(),
          "Invalid direct target accepted");
  Require(guest.JoinDirect("127.0.0.1", host.HostTcpPort(), protocol::RoomId{9999}),
          "Direct join connection failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(guest.GuestRejectReason() == protocol::JoinRejectReason::None,
          "Valid direct join reported rejection");

  network::OnlineLobby wrongRoomHost;
  Require(wrongRoomHost.StartHost("空房间", "房主三", nullptr, protocol::RoomId{7777},
                                  HostConfig()),
          "Third host failed to start");
  network::OnlineLobby wrongGuest;
  Require(wrongGuest.JoinDirect("127.0.0.1", wrongRoomHost.HostTcpPort(),
                                protocol::RoomId{1234}),
          "Wrong room request did not connect");
  Pump(wrongRoomHost, wrongGuest, [&] {
    return wrongGuest.GuestRejectReason() == protocol::JoinRejectReason::RoomNotFound &&
           wrongGuest.LastError() == "房间不存在，可能已关闭";
  });
  Require(!wrongGuest.GuestJoined(), "Wrong room accepted");
  std::cout << "[PASS] OnlineLobby: direct join and room-not-found feedback\n";
}

void SendSetupAction(network::OnlineLobby& lobby, network::OnlineAdventureActionType type,
                     int arg = -1) {
  network::OnlineAdventureAction action;
  action.type = type;
  action.arg = arg;
  Require(lobby.SubmitAdventureAction(action), "Adventure setup action failed");
}

void FinishOnlineSetup(network::OnlineLobby& host, network::OnlineLobby& guest,
                       int hostCharacter = 1, int guestCharacter = 2) {
  SendSetupAction(host, network::OnlineAdventureActionType::ChooseCharacter, hostCharacter);
  SendSetupAction(guest, network::OnlineAdventureActionType::ChooseCharacter, guestCharacter);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    const auto guest_view = guest.AdventureView();
    return view.players.size() == 2 &&
           view.players[0].character == static_cast<std::uint32_t>(hostCharacter) &&
           view.players[1].character == static_cast<std::uint32_t>(guestCharacter) &&
           guest_view.revision == view.revision && guest_view.phase == view.phase;
  });
  SendSetupAction(host, network::OnlineAdventureActionType::ConfirmCharacter);
  SendSetupAction(guest, network::OnlineAdventureActionType::ConfirmCharacter);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.phase == network::OnlineAdventurePhase::AncientSelect &&
           view.players.size() == 2 && view.players[0].characterConfirmed &&
           view.players[1].characterConfirmed &&
           !view.players[0].ancientChoices.empty() && !view.players[1].ancientChoices.empty() &&
           guest.AdventureView().revision == view.revision &&
           guest.AdventureView().phase == network::OnlineAdventurePhase::AncientSelect;
  });
  SendSetupAction(host, network::OnlineAdventureActionType::ChooseAncient, 0);
  SendSetupAction(guest, network::OnlineAdventureActionType::ChooseAncient, 0);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.players.size() == 2 && view.players[0].ancientSelection == 0 &&
           view.players[1].ancientSelection == 0 &&
           guest.AdventureView().revision == view.revision;
  });
  SendSetupAction(host, network::OnlineAdventureActionType::ConfirmAncient);
  SendSetupAction(guest, network::OnlineAdventureActionType::ConfirmAncient);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.phase == network::OnlineAdventurePhase::Map && view.players.size() == 2 &&
           guest.AdventureView().revision == view.revision &&
           guest.AdventureView().phase == network::OnlineAdventurePhase::Map;
  });
}

void CheckAdventureStartAndBattleSync() {
  network::OnlineLobby host;
  Require(host.StartAdventureHost("冒险房间", "房主一", 20261220, protocol::RoomId{6789},
                                  HostConfig()),
          "Adventure host failed to start");
  Require(host.HostClient() != nullptr, "Adventure host state missing");
  Require(!host.StartAdventureBattle() && !host.LastError().empty(),
          "Battle started before both players ready");

  network::OnlineLobby guest;
  Require(guest.StartDiscovery("访客一", GuestConfig(host.HostDiscoveryPort())),
          "Adventure guest discovery failed");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  Require(guest.JoinRoom(guest.Rooms()[0]), "Adventure guest join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Adventure ready failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  Require(host.StartAdventure(), "Adventure start failed");
  Pump(host, guest, [&] {
    return host.HostAdventureStarted() && guest.GuestAdventureStarted();
  });
  Require(host.HostRun() == nullptr && host.HostAdventureHost() == nullptr &&
              host.AdventureView().phase == network::OnlineAdventurePhase::CharacterSelect,
          "Adventure did not start with character selection");
  FinishOnlineSetup(host, guest);
  const auto start_view = host.AdventureView();
  Require(start_view.phase == network::OnlineAdventurePhase::Map &&
              !start_view.available.empty() && start_view.players.size() == 2,
          "Adventure did not open on the first map");
  int chosen = start_view.available[0];
  for (const int id : start_view.available) {
    const auto it = std::find_if(start_view.nodes.begin(), start_view.nodes.end(),
                                 [&](const auto& node) { return node.id == id; });
    if (it != start_view.nodes.end() && it->type == cts::content::RoomType::Monster) {
      chosen = id;
      break;
    }
  }
  const std::uint64_t before_vote = start_view.revision;
  network::OnlineAdventureAction vote;
  vote.type = network::OnlineAdventureActionType::MapVote;
  vote.arg = chosen;
  Require(host.SubmitAdventureAction(vote), "Host map vote failed");
  Require(guest.SubmitAdventureAction(vote), "Guest map vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().revision > before_vote &&
           guest.AdventureView().revision == host.AdventureView().revision &&
           guest.AdventureView().phase != network::OnlineAdventurePhase::Map;
  });
  if (host.AdventureView().phase == network::OnlineAdventurePhase::Battle) {
    Pump(host, guest, [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });
  }

  const auto host_snapshot = host.HostClient()->latestSnapshot();
  const auto guest_snapshot = guest.GuestClient()->latestSnapshot();
  Require(host_snapshot && guest_snapshot &&
              host_snapshot->stamp.battle == guest_snapshot->stamp.battle,
          "Battle snapshots missing or mismatched");
  Require(host_snapshot->players.size() == 2 && !host_snapshot->enemies.empty(),
          "Battle content missing");
  const auto setup = host.HostRun()->StartedSetup();
  Require(setup.has_value() && setup->encounter.size() == host_snapshot->enemies.size(),
          "Started adventure setup missing or encounter mismatch");
  for (std::size_t i = 0; i < setup->encounter.size(); ++i)
  {
    const auto definition = cts::battle::EnemyDefinitionId{
        static_cast<std::uint32_t>(setup->encounter[i])};
    const auto* monster = cts::content::MonsterForDefinition(definition);
    if (monster != nullptr)
    {
      const int expectedHp = cts::battle::EnemyReactions::OpeningHp(
          monster->duo, setup->seed, i, 2);
      Require(host_snapshot->enemies[i].combatant.maxHp == expectedHp &&
                  guest_snapshot->enemies[i].combatant.maxHp == expectedHp,
              "Duo monster HP does not use the 1.8x multiplier");
    }
    const auto& intent = host_snapshot->enemies[i].intent;
    Require(intent.has_value(), "Enemy intent missing at round start");
    if (monster != nullptr)
    {
      const auto* move = monster->FindMove(intent->moveId);
      Require(move != nullptr, "Enemy intent move missing from monster catalog");
      const bool targetsPlayer = std::any_of(
          move->effects.begin(), move->effects.end(), [](const auto& effect) {
            return std::get<cts::battle::PrimitiveEffectSpec>(effect).targets ==
                   cts::battle::TargetBinding::IntentTargets;
          });
      const std::size_t expected = targetsPlayer ? host_snapshot->players.size() : 0;
      Require(intent->targets.size() == expected,
              "Duo enemy intent target count invalid");
      if (targetsPlayer)
      {
        for (const auto target : intent->targets)
        {
          const auto id = static_cast<std::uint64_t>(target);
          Require(id == 1 || id == 2, "Duo enemy intent did not hit all living players");
        }
      }
    }
  }
  Require(guest.GuestClient()->Session()->CurrentSetup().has_value(),
          "Guest did not receive authoritative setup");

  auto host_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      cts::battle::PlayerId{1});
  auto guest_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      cts::battle::PlayerId{2});
  Require(host_facade->GetState().ally.present && guest_facade->GetState().ally.present,
          "Ally view missing in online facade");
  Require(!host_facade->GetState().hand.empty() && !guest_facade->GetState().hand.empty(),
          "Local hand missing in online facade");
  Require(host_facade->GetState().player.hp == host_snapshot->players[0].combatant.hp &&
              guest_facade->GetState().player.hp == host_snapshot->players[1].combatant.hp,
          "Facade did not select local player");

  Require(host_facade->EndTurn().ok(), "Host end turn failed");
  Pump(host, guest, [&] {
    host_facade->Poll();
    guest_facade->Poll();
    return guest_facade->GetState().ally.ready;
  });
  const std::uint64_t guest_revision = guest_facade->Revision();
  Require(guest_facade->EndTurn().ok(), "Guest end turn failed");
  bool round_advanced = false;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  do {
    host.Poll();
    guest.Poll();
    host_facade->Poll();
    guest_facade->Poll();
    if (host_facade->GetState().turn_number >= 2 &&
        guest_facade->GetState().turn_number >= 2) {
      round_advanced = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  Require(round_advanced, "Round did not advance after both players ended turns");
  Require(guest_facade->Revision() > guest_revision, "Guest revision did not advance");
  host.StopHost();
  std::cout << "[PASS] OnlineLobby: adventure start, online facade and round sync\n";
}

bool DriveBattle(network::OnlineLobby& host, network::OnlineLobby& guest,
                 cocosthespire::IBattleFacade& host_facade,
                 cocosthespire::IBattleFacade& guest_facade,
                 std::chrono::seconds timeout = std::chrono::seconds(90)) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  auto act = [](cocosthespire::IBattleFacade& facade) {
    auto& state = facade.GetState();
    if (state.battle_over) return true;
    if (state.pending_choice.active) {
      if (state.pending_choice.read_only || state.pending_choice.option_ids.empty()) {
        return false;
      }
      std::size_t count = static_cast<std::size_t>(
          std::max(1, state.pending_choice.min_count));
      count = std::min(count, state.pending_choice.option_ids.size());
      std::vector<int> chosen(state.pending_choice.option_ids.begin(),
                              state.pending_choice.option_ids.begin() + count);
      cocosthespire::PlayResult result =
          state.pending_choice.card_choice ? facade.ChooseCards(chosen)
                                           : facade.ChooseTargets(chosen);
      return result.ok();
    }
    if (state.phase != cocosthespire::TurnPhase::kPlayerTurn) return false;
    for (int i = static_cast<int>(state.hand.size()) - 1; i >= 0; --i) {
      const auto& card = state.hand[static_cast<std::size_t>(i)];
      if (!card.playable) continue;
      int target = -1;
      if (card.target == cocosthespire::TargetType::kSingleEnemy) {
        for (const auto& enemy : state.enemies) {
          if (enemy.alive) {
            target = enemy.id;
            break;
          }
        }
        if (target < 0) continue;
      }
      if (facade.PlayCard(i, target).ok()) return true;
    }
    return facade.EndTurn().ok();
  };
  while (std::chrono::steady_clock::now() < deadline) {
    host.Poll();
    guest.Poll();
    host_facade.Poll();
    guest_facade.Poll();
    if (host_facade.IsOver() && guest_facade.IsOver()) return true;
    const bool host_acted = act(host_facade);
    const bool guest_acted = act(guest_facade);
    if (!host_acted && !guest_acted) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  return host_facade.IsOver() && guest_facade.IsOver();
}

void StartOnlineAdventure(network::OnlineLobby& host, network::OnlineLobby& guest,
                          std::uint64_t seed) {
  Require(host.StartAdventureHost("整局测试", "房主", seed, protocol::RoomId{6788},
                                  HostConfig()),
          "Adventure host failed to start");
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Adventure guest discovery failed");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  Require(guest.JoinRoom(guest.Rooms()[0]), "Adventure guest join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Adventure ready failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  Require(host.StartAdventure(), "Adventure start failed");
  Pump(host, guest, [&] {
    return host.HostAdventureStarted() && guest.GuestAdventureStarted();
  });
  FinishOnlineSetup(host, guest);
}

void CheckOnlinePlayableBattleLoop() {
  network::OnlineLobby host;
  network::OnlineLobby guest;
  StartOnlineAdventure(host, guest, 20261220);
  auto view = host.AdventureView();
  Require(view.phase == network::OnlineAdventurePhase::Map && !view.available.empty(),
          "Adventure map missing");
  const int chosen = view.available[0];
  network::OnlineAdventureAction vote;
  vote.type = network::OnlineAdventureActionType::MapVote;
  vote.arg = chosen;
  Require(host.SubmitAdventureAction(vote), "Host vote failed");
  Require(guest.SubmitAdventureAction(vote), "Guest vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().phase != network::OnlineAdventurePhase::Map &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  Require(host.AdventureView().phase == network::OnlineAdventurePhase::Battle &&
              host.AdventureView().current == chosen,
          "Same map vote did not enter the shared node");
  Pump(host, guest, [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });

  const auto before_restart_host = host.HostClient()->latestSnapshot();
  Require(before_restart_host.has_value(), "Initial online battle snapshot missing");
  const auto old_battle = before_restart_host->stamp.battle;
  Require(host.RestartAdventureBattle(), "Host reset battle (SL) failed");
  Pump(host, guest, [&] {
    const auto host_snapshot = host.HostClient()->latestSnapshot();
    const auto guest_snapshot = guest.GuestClient()->latestSnapshot();
    return host_snapshot && guest_snapshot &&
           host_snapshot->stamp.battle != old_battle &&
           host_snapshot->stamp.battle == guest_snapshot->stamp.battle &&
           host_snapshot->stamp.version == 1 && host_snapshot->stamp.round == 1 &&
           host.HostBattleStarted() && guest.GuestBattleStarted();
  });
  const auto restarted_host = host.HostClient()->latestSnapshot();
  const auto restarted_guest = guest.GuestClient()->latestSnapshot();
  Require(restarted_host && restarted_guest &&
              restarted_host->players.size() == before_restart_host->players.size() &&
              restarted_host->players[0].combatant.hp ==
                  before_restart_host->players[0].combatant.hp &&
              restarted_host->players[0].hand.size() == 5 &&
              restarted_guest->players[0].hand.size() == 5,
          "Restarted battle did not restore the opening snapshot");

  auto host_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      cts::battle::PlayerId{1});
  auto guest_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      cts::battle::PlayerId{2});
  Require(DriveBattle(host, guest, *host_facade, *guest_facade),
          "Automated online battle did not finish");
  const auto snapshot = host.HostClient()->latestSnapshot();
  Require(snapshot && snapshot->outcome.has_value(), "Battle outcome missing");
  Require(*snapshot->outcome == cts::battle::BattleOutcome::Victory,
          "Automated starter battle was not won");
  Require(host.FinishAdventureBattle(), "Finish adventure battle failed");
  Pump(host, guest, [&] {
    return host.AdventureView().revision > guest.AdventureView().revision ||
           host.AdventureView().phase != network::OnlineAdventurePhase::Battle;
  });
  Pump(host, guest, [&] {
    return host.AdventureView().phase != network::OnlineAdventurePhase::Battle &&
           guest.AdventureView().phase == host.AdventureView().phase &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  for (int step = 0; step < 8; ++step) {
    const auto current = host.AdventureView();
    if (current.phase == network::OnlineAdventurePhase::Map ||
        current.phase == network::OnlineAdventurePhase::Defeat ||
        current.phase == network::OnlineAdventurePhase::Finished) {
      break;
    }
    if (current.phase == network::OnlineAdventurePhase::RewardCards) {
      for (int seat = 0; seat < 2; ++seat) {
        if (current.players[static_cast<std::size_t>(seat)].done) continue;
        network::OnlineAdventureAction pick;
        pick.type = network::OnlineAdventureActionType::ChooseCard;
        pick.arg = current.players[static_cast<std::size_t>(seat)].cards.empty() ? -1 : 0;
        Require(seat == 0 ? host.SubmitAdventureAction(pick)
                          : guest.SubmitAdventureAction(pick),
                "Reward card action failed");
      }
    }
    Pump(host, guest, [&] {
      return host.AdventureView().revision > current.revision &&
             guest.AdventureView().revision == host.AdventureView().revision;
    });
  }
  view = host.AdventureView();
  Require(view.phase == network::OnlineAdventurePhase::Map,
          "Adventure did not return to map after reward");
  Require(view.current == chosen && !view.available.empty(),
          "Adventure did not advance past the cleared floor");
  for (const int id : view.available) {
    for (const auto& node : view.nodes) {
      if (node.id == id) {
        Require(node.floor > view.floor, "Next map choices are not on a later floor");
      }
    }
  }
  const auto nodes_after = view.nodes;
  const bool cleared = std::any_of(nodes_after.begin(), nodes_after.end(),
                                   [&](const auto& node) {
                                     return node.id == chosen && node.visited;
                                   });
  Require(cleared, "Cleared map node not marked visited");

  // 冲突路线：双方各选不同节点，结果必须是二者之一且两端一致。
  Require(view.available.size() >= 2, "Need two available nodes to test route conflict");
  const int host_pick = view.available[0];
  const int guest_pick = view.available[1];
  const std::uint64_t before_conflict = view.revision;
  network::OnlineAdventureAction host_vote = vote;
  host_vote.arg = host_pick;
  network::OnlineAdventureAction guest_vote = vote;
  guest_vote.arg = guest_pick;
  Require(host.SubmitAdventureAction(host_vote), "Host conflict vote failed");
  Require(guest.SubmitAdventureAction(guest_vote), "Guest conflict vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().revision > before_conflict &&
           host.AdventureView().phase != network::OnlineAdventurePhase::Map &&
           host.AdventureView().phase != network::OnlineAdventurePhase::RouteDraw &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  const auto conflict_view = host.AdventureView();
  Require(conflict_view.current == host_pick || conflict_view.current == guest_pick,
          "Route conflict chose a node nobody voted for");
  Require(guest.AdventureView().current == conflict_view.current,
          "Route conflict mismatch between host and guest");
  host.StopHost();
  std::cout << "[PASS] OnlineLobby: automated battle, reward, map advance and route conflict\n";
}

struct FlowStrongSeat {
  cts::content::AdventureSeat Seat(cts::battle::PlayerId id) const {
    const auto kBreak = cts::content::CardId(cts::content::CardPool::Ironclad, 501);
    const auto kSwift = cts::content::CardId(cts::content::CardPool::Colorless, 27);
    cts::content::AncientResult start{
        cts::content::ancient::A03,
        {{kBreak, true}, {kBreak, true}, {kBreak, true}, {kBreak, true},
         {kBreak, true}, {kBreak, true}, {kBreak, true}, {kBreak, true},
         {kSwift, true}, {kSwift, true}},
        200, 200};
    return cts::content::AdventureSeat{id, cts::content::kIroncladCharacter, start};
  }
};

void DriveAdventureBattleToEnd(cts::content::AdventureRun& run,
                               cts::battle::BattleId id) {
  using namespace cts::battle;
  std::uint64_t command_id = 0;
  std::map<PlayerId, std::uint64_t> sequences;
  auto state = run.Snapshot();
  Require(state.stamp.battle == id, "Adventure battle id mismatch");
  auto describe = [](const BattleCommand& command) {
    return std::visit([](const auto& value) {
      using T = std::decay_t<decltype(value)>;
      if constexpr (std::is_same_v<T, PlayCardCommand>)
        return "play:" + std::to_string(static_cast<std::uint64_t>(value.card));
      else if constexpr (std::is_same_v<T, EndTurnCommand>)
        return std::string("end");
      else if constexpr (std::is_same_v<T, ChooseCardsCommand>)
        return std::string("cards");
      else if constexpr (std::is_same_v<T, ChooseTargetCommand>)
        return std::string("targets");
      else
        return std::string("other");
    }, command);
  };
  std::vector<std::string> trace;
  auto submit = [&](const PlayerView& player, BattleCommand command) {
    const std::uint64_t sequence = ++sequences[player.player];
    const auto pending_before = state.pendingChoice.has_value();
    std::string played_info;
    if (const auto* play = std::get_if<PlayCardCommand>(&command))
    {
      for (const auto& card : player.hand)
      {
        if (card.id == play->card)
        {
          const auto* info = cts::content::FindCardInfo(card.definition);
          played_info = " [" + (info ? std::string(info->name) : std::string("?")) +
                        " def=" + std::to_string(static_cast<std::uint64_t>(card.definition)) + "]";
        }
      }
    }
    const auto update = run.Submit(player.player,
                                   {state.stamp, player.player, CommandId{++command_id},
                                    sequence, command});
    if (!update.frame.has_value() || update.stopped) {
      std::string detail = "Adventure command failed seq=" + std::to_string(sequence) +
                           " player=" + std::to_string(static_cast<std::uint64_t>(player.player)) +
                           " hand=" + std::to_string(player.hand.size()) +
                           " energy=" + std::to_string(player.energy) +
                           " phase=" + std::to_string(static_cast<int>(state.phase)) +
                           " round=" + std::to_string(state.stamp.round) +
                           " pending=" + std::to_string(state.pendingChoice.has_value()) +
                           " cmd=" + describe(command);
      detail += char(10);
      for (const auto& line : trace) detail += line + char(10);
      for (std::size_t i = 0; i < state.players.size(); ++i)
      {
        detail += " hand" + std::to_string(i + 1) + ":";
        for (const auto& card : state.players[i].hand)
        {
          const auto* info = cts::content::FindCardInfo(card.definition);
          detail += " " + std::to_string(static_cast<std::uint64_t>(card.id)) + "=" +
                    (info ? std::string(info->name) : std::string("?"));
        }
        detail += char(10);
      }
      for (const auto& result : update.results) {
        detail += " err=" + std::to_string(static_cast<int>(result.error)) +
                  " state=" + std::to_string(static_cast<int>(result.state));
      }
      throw std::runtime_error(detail);
    }
    if (trace.size() > 15) trace.erase(trace.begin());
    std::string line = "  " + describe(command) + played_info + " p=" +
        std::to_string(static_cast<std::uint64_t>(player.player)) +
        " r=" + std::to_string(state.stamp.round) +
        " v=" + std::to_string(state.stamp.version) +
        " pb=" + std::to_string(pending_before) +
        " ->";
    for (const auto& result : update.results)
      line += " st=" + std::to_string(static_cast<int>(result.state)) +
              " e=" + std::to_string(static_cast<int>(result.error));
    const auto& next = *update.frame;
    line += " ->r=" + std::to_string(next.snapshot.stamp.round) +
            " pend=" + std::to_string(next.snapshot.pendingChoice.has_value()) +
            " p1ready=" + std::to_string(next.snapshot.players.size() > 0 && next.snapshot.players[0].ready) +
            " p2ready=" + std::to_string(next.snapshot.players.size() > 1 && next.snapshot.players[1].ready);
    trace.push_back(line);
    state = update.frame->snapshot;
  };
  while (!state.outcome) {
    Require(command_id < 5000, "Adventure battle command budget exceeded");
    if (state.pendingChoice.has_value()) {
      const ChoiceView& choice = *state.pendingChoice;
      const auto owner = std::find_if(state.players.begin(), state.players.end(),
                                      [&](const auto& p) { return p.player == choice.owner; });
      Require(owner != state.players.end(), "Pending choice owner missing");
      const std::size_t need = std::min<std::size_t>(
          choice.options.size(), std::max<std::size_t>(1, choice.rule.minCount));
      if (IsCardChoiceDomain(choice.rule.domain)) {
        ChooseCardsCommand command;
        command.request = choice.request;
        for (std::size_t i = 0; i < need && i < choice.options.size(); ++i) {
          if (const auto* card = std::get_if<CardInstanceId>(&choice.options[i])) {
            command.cards.push_back(*card);
          }
        }
        submit(*owner, command);
      } else {
        ChooseTargetCommand command;
        command.request = choice.request;
        for (std::size_t i = 0; i < need && i < choice.options.size(); ++i) {
          if (const auto* entity = std::get_if<EntityId>(&choice.options[i])) {
            command.targets.push_back(*entity);
          }
        }
        submit(*owner, command);
      }
      continue;
    }
    bool acted = false;
    for (std::size_t i = 0; i < state.players.size() && !state.outcome && !state.pendingChoice.has_value(); ++i) {
      const auto player = state.players[i];
      if (player.combatant.hp <= 0 || player.ready) continue;
      const auto kCoin = cts::content::CardId(cts::content::CardPool::Special, 3);
      const auto kTemptation = cts::content::CardId(cts::content::CardPool::Special, 6);
      BattleCommand command = EndTurnCommand{};
      for (const auto& card : player.hand) {
        if (card.energyCost > player.energy) continue;
        if (card.definition == kCoin)
        {
          if (player.energy >= 2)
          {
            continue;
          }
          bool canSpend = false;
          for (const auto& other : player.hand)
          {
            if (other.id != card.id && other.energyCost > player.energy &&
                other.energyCost <= player.energy + 2)
            {
              canSpend = true;
            }
          }
          if (!canSpend)
          {
            continue;
          }
        }
        if (card.definition == kTemptation && player.hand.size() > 8)
        {
          continue;
        }
        const auto* info = cts::content::FindCardInfo(card.definition);
        if (info == nullptr || !info->playable) continue;
        const auto& form = card.upgraded && info->playable->upgraded
                               ? *info->playable->upgraded
                               : info->playable->base;
        if (form.unplayable)
        {
          continue;
        }
        const auto domain = form.playTargets.domain;
        if (domain == TargetDomain::LivingEnemies) {
          if (form.playTargets.maxCount != 1) continue;
          const auto enemy = std::find_if(state.enemies.begin(), state.enemies.end(),
                                          [](const auto& e) { return e.combatant.hp > 0; });
          if (enemy == state.enemies.end()) continue;
          command = PlayCardCommand{card.id, {enemy->combatant.id}};
        } else if (domain == TargetDomain::None || domain == TargetDomain::Self) {
          command = PlayCardCommand{card.id, {}};
        } else {
          continue;
        }
        break;
      }
      submit(player, command);
      acted = true;
    }
    if (!acted && !state.pendingChoice.has_value()) {
      for (const auto& player : state.players) {
        if (player.combatant.hp > 0 && !player.ready) {
          submit(player, EndTurnCommand{});
          acted = true;
          break;
        }
      }
    }
    Require(acted || state.pendingChoice.has_value(),
            "Adventure battle stuck with no actionable player");
  }
}

void CheckFullOnlineAdventureFlow() {
  constexpr std::uint64_t seed = 236;
  auto map = cts::content::GenerateStageMap(1, seed);
  Require(map.has_value(), "Stage map generation failed");
  FlowStrongSeat strong;
  std::vector<cts::content::AdventureSeat> seats;
  seats.push_back(strong.Seat(cts::battle::PlayerId{1}));
  seats.push_back(strong.Seat(cts::battle::PlayerId{2}));
  cts::content::AdventureRun run(seats, std::move(*map), seed);
  network::OnlineAdventureFlow flow(run, seed);
  flow.Initialize();
  std::map<int, int> visited_types;
  int steps = 0;
  while (steps++ < 2000) {
    auto view = flow.View();
    std::vector<std::uint8_t> encoded = network::EncodeOnlineAdventureView(view);
    network::OnlineAdventureView decoded;
    Require(network::DecodeOnlineAdventureView(encoded, decoded) &&
                decoded.revision == view.revision && decoded.phase == view.phase &&
                decoded.nodes.size() == view.nodes.size() &&
                decoded.players.size() == view.players.size(),
            "Adventure view codec mismatch");

    auto submit = [&](int seat, network::OnlineAdventureAction action) {
      const cts::battle::PlayerId player{static_cast<std::uint64_t>(seat + 1)};
      return flow.Apply(player, action);
    };
    if (view.phase == network::OnlineAdventurePhase::Map) {
      Require(!view.available.empty(), "Map has no available node");
      auto priority = [&](cts::content::RoomType type) {
        switch (type) {
          case cts::content::RoomType::Event: return 0;
          case cts::content::RoomType::Shop: return 1;
          case cts::content::RoomType::Campfire: return 2;
          case cts::content::RoomType::Chest: return 3;
          case cts::content::RoomType::Elite: return 4;
          case cts::content::RoomType::Boss: return 5;
          case cts::content::RoomType::Monster: return 6;
          case cts::content::RoomType::Dragon: return 7;
        }
        return 8;
      };
      int chosen = view.available[0];
      int best = 99;
      for (const int id : view.available) {
        for (const auto& node : view.nodes) {
          if (node.id == id && priority(node.type) < best) {
            best = priority(node.type);
            chosen = id;
          }
        }
      }
      network::OnlineAdventureAction action;
      action.type = network::OnlineAdventureActionType::MapVote;
      action.arg = chosen;
      Require(submit(0, action), "Flow host map vote failed");
      Require(submit(1, action), "Flow guest map vote failed");
      const auto next = flow.View();
      Require(next.current == chosen, "Same vote did not enter node");
      ++visited_types[static_cast<int>(next.phase)];
    } else if (view.phase == network::OnlineAdventurePhase::Battle) {
      const auto pending = flow.TakePendingBattle();
      Require(pending.has_value(), "Battle phase missing pending battle");
      const auto battle = cts::battle::BattleId{static_cast<std::uint64_t>(*pending)};
      const auto started = run.StartBattle(battle, flow.BattleSeed(*pending));
      Require(!started.error.has_value(), "Flow battle start failed");
      DriveAdventureBattleToEnd(run, battle);
      const auto settlement = run.Finish();
      Require(settlement.has_value() && flow.OnBattleFinished(settlement),
              "Flow battle finish failed");
    } else if (view.phase == network::OnlineAdventurePhase::RewardCards) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::ChooseCard;
        action.arg = -1;
        Require(submit(seat, action), "Flow reward card action failed");
        any = true;
      }
      Require(any, "RewardCards phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::RewardRelic ||
               view.phase == network::OnlineAdventurePhase::Chest ||
               view.phase == network::OnlineAdventurePhase::Shop) {
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        if (view.phase == network::OnlineAdventurePhase::Shop) {
          action.type = network::OnlineAdventureActionType::LeaveRoom;
          Require(submit(seat, action), "Flow shop leave failed");
        } else {
          action.type = network::OnlineAdventureActionType::ChooseRelic;
          int slot = -1;
          for (std::size_t i = 0; i < pv.relicChoices.size(); ++i) {
            if (!pv.relicChoices[i].taken) {
              slot = static_cast<int>(i);
              break;
            }
          }
          action.arg = slot;
          Require(submit(seat, action), "Flow relic action failed");
        }
      }
    } else if (view.phase == network::OnlineAdventurePhase::RewardBossRelic) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        Require(!pv.relicChoices.empty(), "Boss relic choices missing");
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::ChooseBossRelic;
        action.arg = 0;
        Require(submit(seat, action), "Flow boss relic action failed");
        any = true;
      }
      Require(any, "Boss relic phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Campfire) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::Camp;
        action.arg = 0;
        action.arg2 = -1;
        Require(submit(seat, action), "Flow camp action failed");
        any = true;
      }
      Require(any, "Campfire phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Event) {
      bool any = false;
      for (int seat = 0; seat < 2 && !any; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.vote >= 0) continue;
        for (std::size_t option = 0; option < view.eventOptions.size(); ++option) {
          network::OnlineAdventureAction action;
          action.type = network::OnlineAdventureActionType::EventVote;
          action.arg = static_cast<int>(option);
          if (submit(seat, action)) {
            any = true;
            break;
          }
        }
      }
      Require(any, "Event phase cannot accept any vote");
    } else if (view.phase == network::OnlineAdventurePhase::EventCards) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done || pv.cards.empty()) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::EventCard;
        action.arg = 0;
        Require(submit(seat, action), "Flow event card action failed");
        any = true;
      }
      Require(any, "EventCards phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Finished ||
               view.phase == network::OnlineAdventurePhase::Defeat) {
      if (view.phase != network::OnlineAdventurePhase::Finished || !view.won || !run.Won())
      {
        std::string detail = "Full online adventure flow did not finish in victory phase=" +
            std::to_string(static_cast<int>(view.phase)) + " won=" + std::to_string(view.won) +
            " runWon=" + std::to_string(run.Won()) + " steps=" + std::to_string(steps) +
            " stage=" + std::to_string(view.stage) + " hp=";
        for (const auto& pv : view.players)
        {
          detail += std::to_string(pv.hp) + "/" + std::to_string(pv.maxHp) + ",";
        }
        throw std::runtime_error(detail);
      }
      Require(view.stage == 4 && run.Resources().Players().size() == 2,
              "Full online adventure final stage or players invalid");
      Require(visited_types.count(static_cast<int>(network::OnlineAdventurePhase::Event)) > 0 &&
                  visited_types.count(static_cast<int>(network::OnlineAdventurePhase::Shop)) > 0,
              "Full flow did not exercise event and shop rooms");
      flow.OnBattleFinished(std::nullopt);
      std::cout << "[PASS] OnlineAdventureFlow: two-player map, rooms, rewards, boss relics, "
                   "stage advance and dragon victory\n";
      return;
    } else {
      Require(false, "Unknown adventure phase");
    }
  }
  {
    auto view = flow.View();
    std::string detail = "Full online adventure flow exceeded step budget phase=" +
        std::to_string(static_cast<int>(view.phase)) + " steps=" + std::to_string(steps) +
        " stage=" + std::to_string(view.stage);
    throw std::runtime_error(detail);
  }
}

}  // namespace

int main() {
  bool ok = true;
  try { CheckDiscoveryJoinAndReady(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby discovery: " << e.what() << '\n';
    ok = false;
  }
  try { CheckDirectJoinAndRejections(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby direct: " << e.what() << '\n';
    ok = false;
  }
  try { CheckAdventureStartAndBattleSync(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby adventure: " << e.what() << '\n';
    ok = false;
  }
  try { CheckOnlinePlayableBattleLoop(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby playable loop: " << e.what() << '\n';
    ok = false;
  }
  try { CheckFullOnlineAdventureFlow(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow full run: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
