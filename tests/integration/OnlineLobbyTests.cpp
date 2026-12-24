/***************************************************************************
  文件名称：OnlineLobbyTests.cpp
  功    能：验证联机大厅的发现、加入、准备及战斗同步，包括手牌重放显示。
  调用关系：独立 CTest 目标 cts_online_lobby_tests；仅本机回环真实 TCP/UDP。
  说    明：使用临时 UDP 发现端口，避免与本机其他测试或真实房间冲突。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Common/BattleFacadeAdapter.h"
#include "Content/AdventureRun.h"
#include "Content/CardCatalog.h"
#include "Content/Monsters.h"
#include "Content/Relics/AncientRelics.h"
#include "Core/Contracts/StatusIds.h"
#include "Integration/OnlineBattleView.h"
#include "Model/PlayerState.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
#include "Network/OnlineAdventure.h"
#include "Network/OnlineLobby.h"
#include "Network/ProtocolConversions.h"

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

// 注入只读战斗帧，不替换正式渲染或数值计算；预览不允许提交命令。
class PreviewClient final : public cocosthespire::IBattleViewClient {
 public:
  cts::battle::BattleSnapshot snapshot{};
  cocosthespire::CardData attack{};
  cocosthespire::CardData skill{};
  int submissions = 0;

  cts::battle::CommandId submit(cts::battle::BattleViewStamp, cts::battle::BattleCommand) override {
    ++submissions;
    return {};
  }
  std::optional<cts::battle::BattleSnapshot> latestSnapshot() const override { return snapshot; }
  std::vector<cts::battle::BattleUpdate> pollUpdates() override { return {}; }
  const cocosthespire::CardData* FindCard(cts::battle::CardDefinitionId id) const override {
    return id == cts::battle::CardDefinitionId{1} ? &attack : &skill;
  }
  std::string EnemyName(cts::battle::EntityId) const override { return "敌人"; }
};

void CheckAimedDamagePreview() {
  using namespace cts::battle;
  using namespace cocosthespire;
  auto client = std::make_unique<PreviewClient>();
  auto* source = client.get();
  source->attack.name = "打击";
  source->attack.damage = 6;
  source->attack.target = TargetType::kSingleEnemy;
  source->skill.type = CardType::kSkill;
  source->skill.target = TargetType::kSingleEnemy;
  source->skill.damage = 3;
  auto& snapshot = source->snapshot;
  snapshot.phase = BattlePhase::PlayerAction;
  snapshot.players.push_back({PlayerId{1}, {EntityId{1}, 50, 50, 0, {{kFocusStatus, 3, std::nullopt}}},
                              3, false, {{CardInstanceId{31}, CardDefinitionId{1}, false, 1},
                                         {CardInstanceId{32}, CardDefinitionId{2}, false, 1}}, {}});
  snapshot.enemies.push_back({{EntityId{10}, 20, 20, 0, {}}, std::nullopt});
  snapshot.enemies.push_back({{EntityId{11}, 20, 20, 0, {{kRendStatus, 1, std::nullopt}}}, std::nullopt});
  snapshot.enemies.push_back({{EntityId{12}, 0, 20, 0, {{kRendStatus, 2, std::nullopt}}}, std::nullopt});

  BattleFacadeAdapter facade(std::move(client));
  Require(facade.GetState().hand[0].damage == 9 && facade.PreviewAttackDamage(31, 11) == 12 &&
          facade.PreviewAttackDamage(31, 10) == 9, "Focus/Rend preview must follow the aimed enemy");
  Require(!facade.PreviewAttackDamage(31, -1) && !facade.PreviewAttackDamage(31, 12) &&
          !facade.PreviewAttackDamage(31, 99) && !facade.PreviewAttackDamage(99, 11) &&
          !facade.PreviewAttackDamage(32, 11), "Only a valid single-target attack against a living enemy can preview");
  snapshot.enemies[1].combatant.statuses.push_back({kVulnerableStatus, 1, std::nullopt});
  Require(facade.PreviewAttackDamage(31, 11) == 18 && facade.GetState().hand[0].damage == 9 &&
          source->submissions == 0, "Preview must use the latest frame without changing the idle card or submitting");
  source->attack.damage = 9;
  source->attack.focus_multiplier = 3;
  Require(facade.PreviewAttackDamage(31, 10) == 18 && facade.PreviewAttackDamage(31, 11) == 40,
          "Crescent Slash must multiply only the Focus portion, then apply Rend and Vulnerable");
  source->attack.target = TargetType::kAllEnemies;
  Require(!facade.PreviewAttackDamage(31, 11), "Group attacks must not preview one enemy as their whole damage");
  for (bool upgraded : {false, true}) {
    const auto definition = cts::content::CardId(cts::content::CardPool::Ronin, 203);
    source->attack = ToCardData(*cts::content::FindCardInfo(definition), upgraded);
    const int base = upgraded ? 8 : 6;
    Require(source->attack.leftmost_damage && source->attack.damage == base,
            "Public card data must recognize the real leftmost effect");
    auto& hand = snapshot.players[0].hand;
    hand = {{CardInstanceId{31}, CardDefinitionId{1}, upgraded, 1},
            {CardInstanceId{33}, CardDefinitionId{1}, upgraded, 1}};
    Require(facade.GetState().hand.front().base_damage == base &&
            facade.GetState().hand.front().damage == base * 3 + 3 &&
            facade.GetState().hand.back().damage == base + 3 &&
            facade.PreviewAttackDamage(31, 11) == (base * 3 + 6) * 3 / 2,
            "Only the leftmost instance triples its base before Focus and target modifiers");
    std::swap(hand[0], hand[1]);
    Require(facade.PreviewAttackDamage(31, 11) == (base + 6) * 3 / 2 &&
            facade.PreviewAttackDamage(33, 10) == base * 3 + 3,
            "Reordering must transfer the leftmost preview to the actual front instance");
  }
  snapshot.players[0].combatant.statuses.push_back({kAttackDexterityViewStatus, 3, std::nullopt});
  source->skill.block = 5;
  source->attack.block = 6;
  snapshot.players[0].hand.push_back({CardInstanceId{32}, CardDefinitionId{2}, false, 1});
  Require(facade.GetState().hand.back().block == 8 && facade.GetState().hand.front().block == 6,
          "Breathing raises Skill block only, disappearing before an Attack's block effect");
  snapshot.enemies[0].intent = EnemyIntent{};
  snapshot.enemies[0].intent->moveId = 701;
  snapshot.enemies[0].combatant.statuses.push_back({kDragonGreedViewStatus, 1, std::nullopt});
  Require(facade.GetState().enemies.front().intent.follow_up == "回合结束：力量 +6 · 格挡 +6",
          "Dragon forecast must reflect the actual hand and energy");
  snapshot.players[0].energy = 1;
  snapshot.players[0].hand.pop_back();
  Require(facade.GetState().enemies.front().intent.follow_up == "回合结束：力量 +2 · 格挡 +4",
          "Dragon forecast must refresh from the same published frame as player resources");
  std::cout << "[PASS] Aimed damage, positional and Breathing previews, and Dragon forecast" << std::endl;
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

// 仅固定战斗环境；牌的效果、抽牌、命令与帧都走正式实现。
class ReplayRegistry final : public cts::content::CardRegistry, public cts::battle::IEnemyPolicy {
 public:
  using CharacterDefinition = cts::battle::CharacterDefinition;
  using EnemyDefinition = cts::battle::EnemyDefinition;
  const CharacterDefinition hero{cts::battle::CharacterDefinitionId{1}, 100, 3, 2, {}, {}};
  const EnemyDefinition enemy{cts::battle::EnemyDefinitionId{1}, 100,
                              cts::battle::EnemyPolicyId{1}, std::nullopt};

  const CharacterDefinition* findCharacter(cts::battle::CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  const EnemyDefinition* findEnemy(cts::battle::EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  const cts::battle::IEnemyPolicy* findEnemyPolicy(cts::battle::EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  cts::battle::EnemyPlan plan(const cts::battle::EnemyDecisionView&,
                            cts::battle::DecisionRandom&) const override {
    return {1, cts::battle::EnemyTargetPolicy::Fixed, {}, {}};
  }
};

void CheckOnlineReplayDisplay(bool upgraded) {
  using namespace cts::battle;
  using cts::content::CardId;
  using cts::content::CardPool;
  static constexpr PlayerId kGuest{2};
  constexpr protocol::RoomId kRoom{7890};
  constexpr std::uint64_t kSeed = 2718;
  constexpr auto kGem = CardId(CardPool::Colorless, 63);
  constexpr auto kDraw = CardId(CardPool::Silent, 218);
  static constexpr auto kAttack = CardId(CardPool::Colorless, 53);
  constexpr auto kBurn = CardId(CardPool::Special, 5);
  const int replays = upgraded ? 3 : 2;

  // 反排入场牌组让宝石、独门技术先上手，唯一可获重放的攻击留在抽牌堆。
  const std::vector<DeckEntry> order{{kGem, upgraded}, {kDraw}, {kAttack}, {kBurn}};
  PlayerState indices;
  for (std::size_t i = 0; i < order.size(); ++i) indices.piles.draw.push_back(CardInstanceId{i});
  DrawSystem::SeedShuffleRandom(indices, kSeed, 1);
  DrawSystem::ShuffleInitialDeck(indices);
  std::vector<DeckEntry> deck(order.size());
  auto top = indices.piles.draw.rbegin();
  for (const auto& entry : order) deck[static_cast<std::size_t>(*top++)] = entry;

  ReplayRegistry registry;
  network::HostAdventure adventure(registry, protocol::RunId{1},
      {{PlayerId{1}, registry.hero.id, 100, 100, {{kAttack}}, {}, 0, {}},
       {kGuest, registry.hero.id, 100, 100, std::move(deck), {}, 0, {}}});
  network::OnlineLobby host;
  network::OnlineLobby guest;
  Require(host.StartHost("Replay fixture", "Host", std::make_unique<network::BattleCoreAdapter>(registry),
                         kRoom, HostConfig()), "Replay host failed to start");
  Require(guest.JoinDirect("127.0.0.1", host.HostTcpPort(), kRoom), "Replay guest join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Replay seats could not ready");
  Pump(host, guest, [&] { return host.BothReady(); });
  Require(adventure.StartRoomBattle(*host.Host(), protocol::BattleId{1}, protocol::AdventureRoomId{1},
                                   kSeed, {network::ToProtocol(registry.enemy.id)}),
          "Replay battle failed to start");
  Pump(host, guest, [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });

  auto& client = *guest.GuestClient();
  cocosthespire::BattleFacadeAdapter facade(std::make_unique<cocosthespire::OnlineBattleView>(client), kGuest);
  const auto seat = [](const BattleSnapshot& snapshot) -> const PlayerView& {
    const auto it = std::find_if(snapshot.players.begin(), snapshot.players.end(),
        [](const auto& player) { return player.player == kGuest; });
    Require(it != snapshot.players.end(), "Replay guest seat missing");
    return *it;
  };
  const auto play = [&](CardDefinitionId definition, std::vector<EntityId> targets = {}) {
    const auto before = client.latestSnapshot().value();
    const auto& hand = seat(before).hand;
    const auto card = std::find_if(hand.begin(), hand.end(),
        [definition](const auto& entry) { return entry.definition == definition; });
    Require(card != hand.end(), "Replay fixture card missing from guest hand");
    const auto id = client.submit(before.stamp, PlayCardCommand{card->id, std::move(targets)});
    Require(id != CommandId{}, "Guest replay command could not be submitted");
    bool resolved = false;
    std::optional<BattleFrame> frame;
    Pump(host, guest, [&] {
      for (auto& update : client.pollUpdates()) {
        Require(!update.stopped, "Replay battle stopped");
        for (const auto& result : update.results) {
          if (result.key.id != id) continue;
          Require(result.state == CommandState::Resolved, "Guest replay command did not resolve");
          resolved = true;
        }
        if (update.frame) frame = std::move(update.frame);
      }
      return resolved && frame &&
             host.HostClient()->latestSnapshot()->stamp.version == frame->snapshot.stamp.version;
    });
    Require(frame->snapshot.stamp.version == before.stamp.version + 1,
            "A single guest command must publish one state advance");
    return std::move(*frame);
  };

  const auto initial = client.latestSnapshot().value();
  Require(seat(initial).piles.draw == 2 && facade.GetState().hand.size() == 2,
          "Replay fixture opening piles are incorrect");
  for (const auto& card : facade.GetState().hand) {
    Require(card.replay == 0 && card.InstanceTags().empty() &&
                card.ListLabel().find("重放") == std::string::npos,
            "An unmodified guest card must not show replay or added keywords");
  }
  play(kGem);
  const auto drawn = play(kDraw);
  const auto& hand = seat(drawn.snapshot).hand;
  const auto attack = std::find_if(hand.begin(), hand.end(), [](const auto& card) {
    return card.definition == kAttack;
  });
  Require(attack != hand.end() && seat(drawn.snapshot).piles.draw == 0,
          "Real draw did not bring the replay target into the guest hand");
  Require(std::count_if(drawn.events.begin(), drawn.events.end(), [&](const auto& event) {
    const auto* draw = std::get_if<CardDrawnEvent>(&event.data);
    return draw && draw->player == kGuest && draw->card.id == attack->id;
  }) == 1, "Guest frame did not record exactly one real draw of the replayed instance");
  const auto host_before = host.HostClient()->latestSnapshot().value();
  const auto& host_hand = seat(host_before).hand;
  const auto authoritative = std::find_if(host_hand.begin(), host_hand.end(), [&](const auto& card) {
    return card.id == attack->id && card.definition == kAttack;
  });
  Require(authoritative != host_hand.end() && authoritative->replay == replays &&
              attack->replay == authoritative->replay && authoritative->addedKeywords == kAddedRetain &&
              attack->addedKeywords == authoritative->addedKeywords,
          "TCP guest hand did not preserve authoritative replay and temporary retain");
  const auto& view = facade.GetState().hand;
  const auto displayed = std::find_if(view.begin(), view.end(), [&](const auto& card) {
    return card.instance_id == static_cast<int>(attack->id);
  });
  const std::string tag = "重放×" + std::to_string(replays);
  Require(displayed != view.end() && displayed->replay == replays && displayed->added_retain &&
              displayed->InstanceTags() == std::vector<std::string>{tag, "保留"} &&
              displayed->ListLabel() == "究极打击  ·  1费  ·  " + tag + "  ·  保留",
          "Guest facade did not display the exact replay count and temporary keyword");

  const auto& enemy = host_before.enemies.at(0).combatant;
  const auto played = play(kAttack, {enemy.id});
  int executions = 0;
  int damage_segments = 0;
  constexpr int kDamage = 14;
  for (const auto& event : played.events) {
    if (const auto* card = std::get_if<CardPlayedEvent>(&event.data)) {
      Require(card->player == kGuest && card->card.id == attack->id, "Wrong replayed instance");
      ++executions;
    }
    if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data)) {
      Require(damage->source == seat(host_before).combatant.id && damage->target == enemy.id &&
                  damage->hpLost == kDamage && damage->blockAbsorbed == 0, "Wrong replay damage segment");
      ++damage_segments;
    }
  }
  const auto host_after = host.HostClient()->latestSnapshot().value();
  const int expected_hp = enemy.hp - kDamage * (1 + replays);
  Require(executions == 1 + replays && damage_segments == executions &&
              host_after.enemies.at(0).combatant.hp == expected_hp &&
              played.snapshot.enemies.at(0).combatant.hp == expected_hp,
          "One guest play must execute and deal damage exactly once plus its displayed replay count");
  Require(seat(played.snapshot).energy == seat(host_before).energy - 1 &&
              seat(played.snapshot).piles.discard == seat(host_before).piles.discard + 1,
          "Replays must not charge or discard the card more than once");
  std::cout << "[PASS] OnlineLobby: guest replay x" << replays << ", temporary retain and exact execution\n";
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
  const auto* guest_session = guest.GuestClient()->Session();
  Require(guest_session && guest_session->CurrentBattleMap().has_value(),
          "The room map must still be available after character and Ancient selection");
#ifdef NDEBUG
  Require(!host.DebugWinAdventureBattle() && !host.HostClient()->latestSnapshot()->outcome,
          "Release must not expose the host's debug victory shortcut");
#endif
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
        pick.arg2 = current.players[static_cast<std::size_t>(seat)].rewardCardGroup;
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

namespace battle = cts::battle;
namespace content = cts::content;
using Action = network::OnlineAdventureActionType;
using Phase = network::OnlineAdventurePhase;
constexpr battle::PlayerId kHostSeat{1};
constexpr battle::PlayerId kGuestSeat{2};

content::StageMap FixtureRoute(std::initializer_list<content::RoomType> types) {
  content::StageMap route;
  route.stage = 1;
  route.boss = content::StageBoss::Taotie;
  for (const auto type : types) {
    const auto index = route.nodes.size();
    if (index != 0) route.nodes.back().next.push_back(index);
    route.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return route;
}

// Inject only the campaign route and starting seats. Guest actions and views pass
// through the production TCP messages; all mutations are performed by the host flow.
class AdventureFlowPair {
 public:
  AdventureFlowPair(content::AdventureRun& run, std::uint64_t seed) : flow_(run, seed) {
    constexpr protocol::RoomId room{6790};
    Require(host_.StartHost("Campaign fixture", "Host", nullptr, room, HostConfig()),
            "Campaign fixture could not open its room");
    Require(guest_.JoinDirect("127.0.0.1", host_.HostTcpPort(), room),
            "Campaign fixture could not connect its guest");
    Pump(host_, guest_, [&] { return host_.Host()->GuestJoined() && guest_.GuestJoined(); });
    Require(host_.ReadyHost(true) && guest_.ReadyGuest(true), "Campaign seats could not ready");
    Pump(host_, guest_, [&] { return host_.BothReady(); });
    host_.Host()->SetAdventureHandler([this](protocol::PlayerId player, const auto& payload) {
      network::OnlineAdventureAction action;
      Require(player == protocol::kGuestPlayer && network::DecodeOnlineAdventureAction(payload, action),
              "Campaign guest action lost its seat or could not be decoded");
      guestResult_ = flow_.Apply(network::ToBattle(player), action);
    });
    flow_.Initialize();
    Publish();
  }

  bool Submit(battle::PlayerId seat, Action type, int arg = -1, int arg2 = -1) {
    return Send(seat, {type, arg, arg2, ++requestId_});
  }

  bool Replay(battle::PlayerId seat, Action type, int arg, int arg2) {
    return Send(seat, {type, arg, arg2, requestId_});
  }

  bool Send(battle::PlayerId seat, const network::OnlineAdventureAction& action) {
    bool accepted;
    if (seat == kHostSeat) {
      accepted = flow_.Apply(seat, action);
    } else {
      Require(seat == kGuestSeat, "Invalid campaign fixture seat");
      guestResult_.reset();
      Require(guest_.GuestClient()->SendAdventureAction(action.requestId,
                  network::EncodeOnlineAdventureAction(action)), "Could not send guest campaign action");
      Pump(host_, guest_, [&] { return guestResult_.has_value(); });
      accepted = *guestResult_;
    }
    Publish();
    return accepted;
  }

  network::OnlineAdventureView View() { return guest_.AdventureView(); }

  void Enter(int node, Phase phase) {
    Require(Submit(kHostSeat, Action::MapVote, node) && Submit(kGuestSeat, Action::MapVote, node),
            "Campaign fixture votes could not enter room");
    const auto view = View();
    Require(view.phase == phase && view.current == node, "Campaign fixture entered wrong room");
  }

  void WinBattle(content::AdventureRun& run) {
    const auto pending = flow_.TakePendingBattle();
    Require(pending.has_value(), "Missing fixture battle");
    const battle::BattleId id{static_cast<std::uint64_t>(*pending)};
    Require(run.StartBattle(id, flow_.BattleSeed(*pending)).update.frame.has_value() &&
            run.DebugWin(id).frame.has_value() && flow_.OnBattleFinished(run.Finish()),
            "Could not settle fixture battle");
    Publish();
  }

 private:
  void Publish() {
    const auto view = flow_.View();
    const auto encoded = network::EncodeOnlineAdventureView(view);
    Require(host_.Host()->SendAdventureState(view.revision, encoded), "Could not send campaign state");
    Pump(host_, guest_, [&] {
      return guest_.GuestAdventureStarted() && guest_.AdventureView().revision == view.revision;
    });
    Require(network::EncodeOnlineAdventureView(guest_.AdventureView()) == encoded,
            "Guest campaign view differs from the authoritative view");
  }

  network::OnlineAdventureFlow flow_;
  network::OnlineLobby host_;
  network::OnlineLobby guest_;
  std::optional<bool> guestResult_;
  std::uint64_t requestId_ = 0;
};

void CheckOnlineBossStamp() {
  constexpr std::uint64_t seed = 293;
  constexpr battle::BattleId first{901};
  const auto stamp = content::BossRelicId(content::StageBoss::Mirror, 3);
  const auto stampId = static_cast<std::uint64_t>(stamp);
  const auto strike = content::CardId(content::CardPool::Ironclad, 1);
  const auto bound = content::CardId(content::CardPool::Special, 7);
  const auto eventBase = content::CardId(content::CardPool::Event, 21);
  const auto eventNext = content::CardId(content::CardPool::Event, 22);
  auto seat = [&](battle::PlayerId player, std::size_t boundIndex) {
    auto deck = content::StarterDeck(content::CardPool::Ironclad);
    deck[boundIndex] = {bound};
    deck[2] = {strike, true};
    if (player == kGuestSeat) deck.push_back({eventBase});
    return content::AdventureSeat{player, content::kIroncladCharacter,
        content::AncientResult{content::ancient::C01, std::move(deck), 80, 80}};
  };
  using content::RoomType;
  content::AdventureRun run({seat(kHostSeat, 0), seat(kGuestSeat, 1)}, FixtureRoute({RoomType::Boss}), seed);
  Require(run.Enter(0) && run.StartBattle(first, seed).update.frame && run.DebugWin(first).frame &&
          run.Finish(), "Could not prepare stage one for the stamp fixture");
  struct FirstPick final : battle::DecisionRandom {
    std::uint32_t uniformIndex(std::uint32_t) override { return 0; }
  } random;
  for (const auto player : {kHostSeat, kGuestSeat}) {
    Require(run.OpenCards(first, player, random) && run.ChooseCard(first, player, std::nullopt),
            "Stage one reward could not be skipped");
  }
  for (const auto player : {kHostSeat, kGuestSeat}) {
    const auto offer = run.OpenBossRelics(player);
    Require(offer && run.ChooseBossRelic(player, offer->boss, offer->relics[2]), "Stage one relic failed");
  }
  auto mirror = FixtureRoute({RoomType::Boss});
  mirror.stage = 2;
  mirror.boss = content::StageBoss::Mirror;
  Require(run.AdvanceStage(std::move(mirror)), "Could not advance to Mirror fixture");
  AdventureFlowPair pair(run, seed);
  pair.Enter(0, Phase::Battle);
  pair.WinBattle(run);
  for (int i = 0; i < 2; ++i) {
    const auto view = pair.View();
    Require(view.phase == Phase::RewardCards && pair.Submit(i == 0 ? kHostSeat : kGuestSeat,
            Action::ChooseCard, -1, view.players[i].rewardCardGroup), "Mirror card reward failed");
  }
  const auto before = pair.View();
  const auto& host = before.players[0];
  const auto& guest = before.players[1];
  const int eventIndex = static_cast<int>(guest.deckCards.size()) - 1;
  const auto hasTarget = [](const auto& player, std::size_t index) {
    return std::binary_search(player.bossStampTargets.begin(), player.bossStampTargets.end(), index);
  };
  Require(before.phase == Phase::RewardBossRelic && host.relicChoices.at(2).id == stampId &&
          guest.relicChoices.at(2).id == stampId && !hasTarget(host, 0) && hasTarget(guest, 0) &&
          hasTarget(host, 1) && !hasTarget(guest, 1) && !hasTarget(host, eventIndex) &&
          hasTarget(guest, eventIndex), "Stamp did not sync the actual slots for each owner");
  for (const auto invalid : {-1, 1, eventIndex + 1}) {
    Require(!pair.Submit(kGuestSeat, Action::ChooseBossRelic, 2, invalid) &&
            network::EncodeOnlineAdventureView(pair.View()) == network::EncodeOnlineAdventureView(before) &&
            !run.Resources().Assets(kGuestSeat)->relics.count(stamp),
            "Missing, out-of-range or host-only stamp slot changed the authoritative view");
  }
  auto malformed = before;
  malformed.players[1].bossStampTargets.push_back(guest.deckCards.size());
  network::OnlineAdventureView rejected;
  Require(!network::DecodeOnlineAdventureView(network::EncodeOnlineAdventureView(malformed), rejected),
          "Stamp view codec accepted an out-of-range target");

  Require(pair.Submit(kGuestSeat, Action::ChooseBossRelic, 2, eventIndex), "Guest stamp target was rejected");
  const auto waiting = pair.View();
  const auto& guestAfter = waiting.players[1];
  Require(waiting.phase == Phase::RewardBossRelic && guestAfter.done && !waiting.players[0].done &&
          guestAfter.bossStampTargets.empty() && guestAfter.deckSize == guest.deckSize + 1 &&
          guestAfter.deckCards[eventIndex].definition == static_cast<std::uint32_t>(eventNext) &&
          guestAfter.deckCards.back().definition == static_cast<std::uint32_t>(eventNext) &&
          !guestAfter.deckCards[eventIndex].upgraded && !guestAfter.deckCards.back().upgraded &&
          waiting.players[0].deckSize == host.deckSize &&
          !pair.Replay(kGuestSeat, Action::ChooseBossRelic, 2, eventIndex) &&
          !pair.Submit(kGuestSeat, Action::ChooseBossRelic, 2, eventIndex) &&
          network::EncodeOnlineAdventureView(pair.View()) == network::EncodeOnlineAdventureView(waiting),
          "Guest stamp did not upgrade then copy exactly once, or modified the other owner");

  Require(pair.Submit(kHostSeat, Action::ChooseBossRelic, 2, 1) && pair.View().phase == Phase::Map &&
          pair.View().stage == 3 && !pair.Submit(kGuestSeat, Action::ChooseBossRelic, 2, eventIndex),
          "Both owners must finish before advancing, and old actions must then fail");
  const auto& deck = run.Resources().Players()[0].deck;
  Require(deck.size() == host.deckCards.size() + 1 && deck[1].definition == strike && deck[1].upgraded &&
          deck[2].definition == strike && deck[2].upgraded && deck.back().definition == strike &&
          deck.back().upgraded && !deck[3].upgraded,
          "Host stamp did not modify only the chosen duplicate and append one copy");
  std::cout << "[PASS] OnlineAdventureFlow: B04-3 owner slots, real upgrades, invalid/stale and duplicate actions\n";
}

void CheckShopMembership() {
  constexpr auto membership = content::ShopRelic(9);
  const auto route = FixtureRoute({content::RoomType::Shop, content::RoomType::Shop});
  content::AncientResult funded{content::ancient::C01,
      content::StarterDeck(content::CardPool::Ironclad), 80, 80};
  funded.goldBonus = 1000;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, funded}, {kGuestSeat, content::kIroncladCharacter, funded}};
  const auto hasMembership = [membership](const auto& slot) {
    return slot.id == membership;
  };
  const auto regularPurchase = [](const auto& slot) {
    const auto* info = content::FindRelicInfo(slot.id);
    return info && info->source == content::RelicSource::Regular &&
           slot.id != content::RareRelic(19);  // That relic grants gold on acquisition.
  };
  std::optional<std::uint64_t> fixtureSeed;
  for (std::uint64_t seed = 0; seed < 256 && !fixtureSeed; ++seed) {
    content::AdventureRun probe(seats, route, seed);
    if (!probe.Enter(0)) continue;
    const auto guestOffer = probe.OpenRelics(kGuestSeat);
    const auto hostOffer = probe.OpenRelics(kHostSeat);
    const auto& cards = probe.Resources().Assets(kGuestSeat)->shops.at({1, 0}).cards;
    if (guestOffer && hostOffer &&
        std::any_of(guestOffer->slots.begin(), guestOffer->slots.end(), hasMembership) &&
        std::none_of(hostOffer->slots.begin(), hostOffer->slots.end(), hasMembership) &&
        std::any_of(guestOffer->slots.begin(), guestOffer->slots.end(), regularPurchase) &&
        std::any_of(hostOffer->slots.begin(), hostOffer->slots.end(), regularPurchase) &&
        std::any_of(cards.begin(), cards.end(), [](const auto& item) {
          return item.halfPriceCard && item.price % 4 == 1;  // Detects rounding between discounts.
        })) {
      fixtureSeed = seed;
    }
  }
  Require(fixtureSeed.has_value(), "Could not find a shop with SH09 and a rounding-sensitive sale card");
  content::AdventureRun run(seats, route, *fixtureSeed);
  AdventureFlowPair pair(run, *fixtureSeed);
  const auto& resources = run.Resources();
  pair.Enter(0, Phase::Shop);

  const auto initial = pair.View();
  const auto slotFor = [&](std::size_t seat, const auto& predicate) {
    const auto& slots = resources.Assets(seats.at(seat).player)->relicOffers.at({1, 0}).slots;
    const auto it = std::find_if(slots.begin(), slots.end(), predicate);
    Require(it != slots.end(), "Expected relic not found on fixture shelf");
    return static_cast<std::size_t>(it - slots.begin());
  };
  const auto membershipSlot = slotFor(1, hasMembership);
  const auto membershipPrice = resources.Assets(kGuestSeat)->relicOffers.at({1, 0}).slots[membershipSlot].price;
  Require(membershipPrice > 0 && initial.players.at(1).relicChoices.at(membershipSlot).price == membershipPrice &&
              initial.players.at(0).removalPrice == 75 && initial.players.at(1).removalPrice == 75,
          "SH09 must be offered at its locked full price before purchase");
  Require(pair.Submit(kGuestSeat, Action::ShopBuyRelic, static_cast<int>(membershipSlot)),
          "Guest could not buy SH09");
  const auto discounted = pair.View();
  Require(resources.Assets(kGuestSeat)->relics.count(membership) &&
              !resources.Assets(kHostSeat)->relics.count(membership) &&
              discounted.players.at(1).gold == initial.players.at(1).gold - membershipPrice &&
              discounted.players.at(1).relicChoices.at(membershipSlot).taken &&
              discounted.players.at(0).gold == initial.players.at(0).gold,
          "SH09 must charge its old price and belong solely to the buying seat");

  // Compare to locked, undiscounted merchandise, not to another pricing API.
  const auto checkPrices = [&](const network::OnlineAdventureView& view, int node,
                               int fullRemoval, int memberRemoval) {
    for (std::size_t seat = 0; seat < seats.size(); ++seat) {
      const bool member = seat == 1;
      const auto* assets = resources.Assets(seats[seat].player);
      const auto& stock = assets->shops.at({1, node});
      const auto& relics = assets->relicOffers.at({1, node}).slots;
      const auto& player = view.players.at(seat);
      const auto rounded = [](int raw, int divisor) { return (raw + divisor / 2) / divisor; };
      const int factor = member ? 2 : 1;
      Require(player.player == static_cast<std::uint64_t>(seats[seat].player) &&
                  player.removalPrice == (member ? memberRemoval : fullRemoval) &&
                  player.shopCards.size() == stock.cards.size() &&
                  player.shopPotions.size() == stock.potions.size() && player.relicChoices.size() == relics.size(),
              "Shop view used the wrong seat, stock, or removal price");
      for (std::size_t i = 0; i < stock.cards.size(); ++i) {
        const auto& raw = stock.cards[i];
        const auto& shown = player.shopCards[i];
        Require(!shown.sold && shown.card.definition == static_cast<std::uint32_t>(raw.card.definition) &&
                    shown.card.upgraded == raw.card.upgraded &&
                    shown.price == rounded(raw.price, factor * (raw.halfPriceCard ? 2 : 1)),
                "Card price must combine the sale and seat's SH09 before rounding once");
      }
      for (std::size_t i = 0; i < stock.potions.size(); ++i) {
        const auto& shown = player.shopPotions[i];
        Require(!shown.sold && shown.potion == static_cast<std::uint32_t>(stock.potions[i].potion) &&
                    shown.price == rounded(stock.potions[i].price, factor),
                "Potion stock or membership price is incorrect");
      }
      for (std::size_t i = 0; i < relics.size(); ++i) {
        const auto& shown = player.relicChoices[i];
        Require(shown.id == static_cast<std::uint64_t>(relics[i].id) && shown.taken == relics[i].taken &&
                    (shown.taken || shown.price == rounded(relics[i].price, factor)),
                "Unsold relic must show the buying seat's actual price");
      }
    }
  };
  checkPrices(discounted, 0, 75, 38);
  for (std::size_t seat = 0; seat < seats.size(); ++seat) {
    const auto id = seats[seat].player;
    const auto& rawCards = resources.Assets(id)->shops.at({1, 0}).cards;
    const auto sale = std::find_if(rawCards.begin(), rawCards.end(), [](const auto& item) {
      return item.halfPriceCard;
    });
    Require(sale != rawCards.end(), "Fixture missing the sale card");
    const auto cardSlot = static_cast<std::size_t>(sale - rawCards.begin());
    const auto relicSlot = slotFor(seat, regularPurchase);
    const auto relic = resources.Assets(id)->relicOffers.at({1, 0}).slots[relicSlot].id;
    const auto begin = pair.View();
    const auto& stock = begin.players.at(seat);
    const auto peerGold = begin.players.at(1 - seat).gold;
    const auto peerDeck = resources.Players().at(1 - seat).deck;
    const auto peerId = seats[1 - seat].player;
    const auto peerRelics = resources.Assets(peerId)->relics;
    const auto peerPotions = resources.Assets(peerId)->potions.held();
    const auto peerRemovals = resources.Assets(peerId)->removalShops;
    const auto sameCard = [](const auto& a, const auto& b) {
      return a.definition == b.definition && a.upgraded == b.upgraded;
    };
    const auto purchase = [&](Action action, std::size_t slot, int cost, int target = -1) {
      const auto before = pair.View().players.at(seat).gold;
      Require(pair.Submit(id, action, static_cast<int>(slot), target), "Shop purchase failed");
      const auto after = pair.View();
      const auto& currentPeerDeck = resources.Players().at(1 - seat).deck;
      const auto* peer = resources.Assets(peerId);
      Require(after.players.at(seat).gold == before - cost && resources.Players().at(seat).gold == before - cost &&
                  after.players.at(1 - seat).gold == peerGold &&
                  std::equal(currentPeerDeck.begin(), currentPeerDeck.end(), peerDeck.begin(), peerDeck.end(), sameCard) &&
                  peer->relics == peerRelics && peer->potions.held() == peerPotions && peer->removalShops == peerRemovals,
              "Shop transaction must deduct exactly the shown price and change only the buying seat");
      Require(!pair.Submit(id, action, static_cast<int>(slot), target) &&
                  pair.View().players.at(seat).gold == before - cost, "Shop transaction applied twice");
      return after.players.at(seat);
    };
    const auto card = stock.shopCards.at(cardSlot).card;
    const auto afterCard = purchase(Action::ShopBuyCard, cardSlot, stock.shopCards.at(cardSlot).price);
    const auto& added = resources.Players().at(seat).deck.back();
    Require(afterCard.shopCards.at(cardSlot).sold && afterCard.deckSize == stock.deckSize + 1 &&
                static_cast<std::uint32_t>(added.definition) == card.definition && added.upgraded == card.upgraded,
            "The paid card was not added to the buyer's deck");
    const auto afterPotion = purchase(Action::ShopBuyPotion, 0, stock.shopPotions.at(0).price);
    Require(afterPotion.shopPotions.at(0).sold && resources.Assets(id)->potions.held() ==
                std::vector{static_cast<content::PotionId>(stock.shopPotions.at(0).potion)},
            "The paid potion was not added to the buyer's inventory");
    const auto afterRelic = purchase(Action::ShopBuyRelic, relicSlot, stock.relicChoices.at(relicSlot).price);
    Require(afterRelic.relicChoices.at(relicSlot).taken && resources.Assets(id)->relics.count(relic),
            "The paid relic was not granted to its buyer");
    const auto beforeRemoval = resources.Players().at(seat).deck;
    const auto afterRemoval = purchase(Action::ShopRemoveCard, 0, stock.removalPrice, 0);
    const auto& remaining = resources.Players().at(seat).deck;
    Require(afterRemoval.removalPrice == 0 && afterRemoval.deckSize + 1 == afterRelic.deckSize &&
                std::equal(remaining.begin(), remaining.end(), beforeRemoval.begin() + 1, beforeRemoval.end(), sameCard) &&
                resources.Assets(id)->removalShops.count({1, 0}),
            "Paid removal must delete the selected card and close only that seat's service");
  }
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) && pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Seats could not leave the first shop");
  pair.Enter(1, Phase::Shop);
  checkPrices(pair.View(), 1, 100, 50);
  std::cout << "[PASS] OnlineAdventureFlow: SH09 per-seat prices, purchases and persistent discount\n";
}

void CheckOnlineEventCardReceipt() {
  const auto route = FixtureRoute({content::RoomType::Chest, content::RoomType::Event, content::RoomType::Shop});
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter}, {kGuestSeat, content::kRoninCharacter}};
  std::set<content::EventId> seen;
  for (const auto& event : content::EventCatalog())
    if (event.id != content::EventId::T02) seen.insert(event.id);
  std::optional<std::uint64_t> seed;
  for (std::uint64_t i = 0; i < 256 && !seed; ++i) {
    content::AdventureRun trial(seats, route, i, seen);
    if (trial.Enter(0) && trial.ChooseRelic(kHostSeat, 1, 0, std::nullopt) &&
        trial.ChooseRelic(kGuestSeat, 1, 0, std::nullopt) && trial.Enter(1) &&
        trial.Rooms().Current() && trial.Rooms().Current()->id == content::EventId::T02)
      seed = i;
  }
  Require(seed.has_value(), "Could not find the card transformation event");
  content::AdventureRun run(seats, route, *seed, seen);
  AdventureFlowPair pair(run, *seed);
  pair.Enter(0, Phase::Chest);
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) && pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Could not leave the starting chest");
  pair.Enter(1, Phase::Event);
  Require(pair.Submit(kGuestSeat, Action::EventVote, 1) && pair.View().eventCardNoticeId == 0,
          "A vote alone may not reveal a card mutation");
  Require(pair.Submit(kHostSeat, Action::EventVote, 1), "Could not settle the transformation event");
  const auto settled = pair.View();
  Require(settled.phase == Phase::Map && settled.eventCardNoticeId != 0 && settled.players.size() == 2,
          "The settled event must publish a single notice revision");
  for (const auto& player : settled.players) {
    Require(player.eventCardNotices.size() == 1, "Each seat must receive exactly its own transformation");
    const auto& notice = player.eventCardNotices.front();
    const auto in_deck = std::any_of(player.deckCards.begin(), player.deckCards.end(), [&](const auto& card) {
      return card.definition == notice.card.definition && card.upgraded == notice.card.upgraded;
    });
    Require(notice.previous && notice.previous->definition != notice.card.definition && in_deck,
            "The notice must contain the actual resulting form and original card");
  }
  pair.Enter(2, Phase::Shop);
  Require(pair.View().eventCardNoticeId == 0 && pair.View().players[1].eventCardNotices.empty(),
          "The notice must not carry over to a different room");
  std::cout << "[PASS] Co-op event card reveal follows the host receipt" << std::endl;
}

void CheckT27TradeTargets() {
  constexpr auto hostRelic = content::CommonRelic(2);
  constexpr auto guestStarterRelic = content::CommonRelic(1);
  const auto route = FixtureRoute({content::RoomType::Chest, content::RoomType::Event, content::RoomType::Shop});
  content::AncientResult hostStart{content::ancient::A02,
      content::StarterDeck(content::CardPool::Ironclad), 80, 80};
  content::AncientResult guestStart = hostStart;
  hostStart.shownRelic = hostStart.gainedRelic = hostRelic;
  guestStart.shownRelic = guestStart.gainedRelic = guestStarterRelic;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, hostStart}, {kGuestSeat, content::kIroncladCharacter, guestStart}};
  std::set<content::EventId> seen;
  for (const auto& event : content::EventCatalog()) {
    if (event.id != content::EventId::T27) seen.insert(event.id);
  }
  std::optional<std::uint64_t> fixtureSeed;
  battle::RelicDefinitionId selected{};
  for (std::uint64_t seed = 0; seed < 256 && !fixtureSeed; ++seed) {
    content::AdventureRun probe(seats, route, seed, seen);
    if (!probe.Enter(0)) continue;
    const auto offer = probe.OpenRelics(kGuestSeat);
    if (!offer || offer->slots.empty()) continue;
    const auto id = offer->slots.front().id;
    if (id == hostRelic || id <= guestStarterRelic || !content::CanTradeInRelic(id)) continue;
    if (probe.ChooseRelic(kGuestSeat, 1, 0, 0) && probe.ChooseRelic(kHostSeat, 1, 0, std::nullopt) &&
        probe.Enter(1) && probe.Rooms().Current() &&
        probe.Rooms().Current()->id == content::EventId::T27) {
      fixtureSeed = seed;
      selected = id;
    }
  }
  Require(fixtureSeed.has_value(), "Could not find T27 with two eligible guest relics");
  content::AdventureRun run(seats, route, *fixtureSeed, seen);
  AdventureFlowPair pair(run, *fixtureSeed);
  const auto& resources = run.Resources();
  pair.Enter(0, Phase::Chest);
  Require(pair.Submit(kGuestSeat, Action::ChooseRelic, 0) && pair.Submit(kHostSeat, Action::LeaveRoom),
          "Guest could not claim the second tradeable relic from a real chest");
  pair.Enter(1, Phase::Event);
  const auto entered = pair.View();
  Require(entered.eventTrade && entered.eventOptions.size() == 2 &&
              entered.players.at(0).eventTradeCandidates == std::vector{hostRelic} &&
              entered.players.at(1).eventTradeCandidates == std::vector{guestStarterRelic, selected},
          "T27 must send each seat its eligible owned relic IDs");
  const auto hostBefore = resources.Assets(kHostSeat)->relics;
  const auto guestBefore = resources.Assets(kGuestSeat)->relics;
  const auto target = static_cast<int>(selected);
  const auto stillWaiting = [&](bool guestDone) {
    const auto view = pair.View();
    Require(view.phase == Phase::Event && view.eventTrade && !view.players.at(0).done &&
                view.players.at(0).vote == -1 && view.players.at(1).done == guestDone &&
                view.players.at(1).vote == (guestDone ? 0 : -1) &&
                resources.Assets(kHostSeat)->relics == hostBefore && resources.Assets(kGuestSeat)->relics == guestBefore &&
                !run.Rooms().Receipt(1), "T27 mutated the run or confirmed the wrong seat before both chose");
  };

  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0, 1) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0, static_cast<int>(hostRelic)) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0, static_cast<int>(content::ancient::A02)),
          "T27 accepted a missing, index, other-seat, or untradeable target");
  stillWaiting(false);
  Require(pair.Submit(kGuestSeat, Action::EventVote, 0, target), "Guest's selected T27 trade failed");
  stillWaiting(true);
  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0, static_cast<int>(guestStarterRelic)) &&
              !pair.Submit(kHostSeat, Action::EventVote, 0, target) &&
              !pair.Submit(kHostSeat, Action::EventVote, 1, static_cast<int>(hostRelic)),
          "T27 allowed a confirmed seat to switch, a foreign trade, or a leave with a target");
  stillWaiting(true);
  Require(pair.Submit(kHostSeat, Action::EventVote, 1), "Host's independent leave did not settle T27");
  const auto settled = pair.View();
  const auto* receipt = run.Rooms().Receipt(1);
  Require(settled.phase == Phase::Map && !settled.eventTrade && settled.available == std::vector{2} &&
              receipt && receipt->id == content::EventId::T27 && !receipt->option && receipt->changes.size() == 2,
          "T27 did not settle the separate seat choices and return to the map");
  const auto change = [&](battle::PlayerId player) -> const content::EventChange& {
    const auto it = std::find_if(receipt->changes.begin(), receipt->changes.end(),
                                [&](const auto& value) { return value.player == player; });
    Require(it != receipt->changes.end(), "T27 receipt is missing a seat");
    return *it;
  };
  const auto* guestAssets = resources.Assets(kGuestSeat);
  const auto& offer = guestAssets->relicOffers.at({1, 1});
  Require(offer.closed && offer.slots.size() == 1 && offer.slots.front().taken,
          "T27 did not close a single paid-out reward");
  const auto reward = offer.slots.front().id;
  const auto* rewardInfo = content::FindRelicInfo(reward);
  auto expectedGuestRelics = guestBefore;
  expectedGuestRelics.erase(selected);
  expectedGuestRelics.insert(reward);
  Require(change(kHostSeat).option == 1 && !change(kHostSeat).tradedRelic &&
              change(kGuestSeat).option == 0 && change(kGuestSeat).tradedRelic == selected &&
              rewardInfo && rewardInfo->source == content::RelicSource::Regular &&
              rewardInfo->rarity == content::Rarity::Uncommon && !guestBefore.count(reward) &&
              guestAssets->relics == expectedGuestRelics && resources.Assets(kHostSeat)->relics == hostBefore,
          "T27 must exchange the guest-selected non-first relic for one regular uncommon, leaving the host untouched");
  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0, target) &&
              !pair.Submit(kHostSeat, Action::EventVote, 1) &&
              resources.Assets(kGuestSeat)->relics == expectedGuestRelics &&
              resources.Assets(kHostSeat)->relics == hostBefore,
          "T27 replayed a completed transaction");
  pair.Enter(2, Phase::Shop);
  Require(!pair.View().eventTrade && resources.Assets(kGuestSeat)->relics == expectedGuestRelics,
          "T27 did not allow the run to continue with the settled relics");
  std::cout << "[PASS] OnlineAdventureFlow: T27 actual seat targets, wait, single settlement and continuation\n";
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
        action.arg2 = pv.rewardCardGroup;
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
          if (view.eventTrade && option == 0) {
            if (pv.eventTradeCandidates.empty()) continue;
            action.arg2 = static_cast<int>(pv.eventTradeCandidates.front());
          }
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
  try { CheckAimedDamagePreview(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] aim preview: " << e.what() << '\n';
    ok = false;
  }
  try { CheckAdventureStartAndBattleSync(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby adventure: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineReplayDisplay(false);
    CheckOnlineReplayDisplay(true);
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby replay display: " << e.what() << '\n';
    ok = false;
  }
  try { CheckOnlinePlayableBattleLoop(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby playable loop: " << e.what() << '\n';
    ok = false;
  }
  try { CheckOnlineBossStamp(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow B04-3: " << e.what() << '\n';
    return 1;
  }
  try { CheckShopMembership(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow SH09: " << e.what() << '\n';
    ok = false;
  }
  try { CheckOnlineEventCardReceipt(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] Online event card receipt: " << e.what() << std::endl;
    ok = false;
  }
  try { CheckT27TradeTargets(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow T27: " << e.what() << '\n';
    ok = false;
  }
  try { CheckFullOnlineAdventureFlow(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow full run: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
