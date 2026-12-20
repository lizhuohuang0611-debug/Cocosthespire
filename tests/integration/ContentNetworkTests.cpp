/***************************************************************************
  文件名称：ContentNetworkTests.cpp
  功    能：联合验证 B 的正式卡牌库、A 的公共核心、D 的真实 TCP 客户端。
  调用关系：独立 CTest 目标 cts_content_network_tests；不接触内部 BattleState。
  说    明：单牌回归和数值基线使用受控夹具。角色选牌与巨龙战直接使用正式
            BattleContent()；只在回环地址启动房主，不创建第二份访客战斗。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Core/Contracts/GameState.h"
#include "Core/Contracts/LocalBattleClient.h"
#include "Core/Contracts/StatusIds.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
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
constexpr battle::CharacterDefinitionId kHero{9001};
constexpr battle::EnemyDefinitionId kEnemy{9001};
constexpr battle::EnemyPolicyId kPolicy{9001};
constexpr auto kStrike = content::CardId(content::CardPool::Ironclad, 1);
constexpr auto kDefend = content::CardId(content::CardPool::Ironclad, 2);
constexpr auto kBash = content::CardId(content::CardPool::Ironclad, 3);
constexpr auto kBodySlam = content::CardId(content::CardPool::Ironclad, 102);
constexpr auto kReward = content::CardId(content::CardPool::Ironclad, 109);
constexpr auto kPoison = content::CardId(content::CardPool::Silent, 105);
constexpr auto kGuestStrike = content::CardId(content::CardPool::Silent, 1);
constexpr auto kSurvivor = content::CardId(content::CardPool::Silent, 4);
constexpr auto kPrepare = content::CardId(content::CardPool::Ronin, 4);
constexpr protocol::RoomId kRoom{501};
constexpr std::uint64_t kSeed = 2026;

/***************************************************************************
  函数名称：Require
  功    能：遇到违反集成预期的条件时停止当前场景并报告原因。
  输入参数：condition、message：断言与说明。
  返 回 值：无。
  说    明：抛出异常以保证 Release 构建同样执行测试。
 **************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：IntegrationRegistry
  功    能：继承真实 B 卡牌和自定义规则，提供固定数值供基线测试使用。
  说    明：不覆盖 findCard / findRule；无测试专用卡牌、无替身 BattleSystem。
 **************************************************************************/
class IntegrationRegistry final : public content::CardRegistry,
                                  public battle::IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：IntegrationRegistry
    功    能：建立固定基础属性与可预测敌人生命值。
    输入参数：enemy_hp：测试敌人的初始生命值；energy：夹具初始能量。
    返 回 值：无。
    说    明：角色采用固定 50 HP、默认 3 能量、5 抽牌；不是 B 的正式角色配置。
   ***************************************************************************/
  explicit IntegrationRegistry(int enemy_hp, int energy = 3)
      : hero_{kHero, 50, energy, 5, content::StarterDeck(content::CardPool::Ironclad), {}},
        enemy_{kEnemy, enemy_hp, kPolicy} {}

  /***************************************************************************
    函数名称：findCharacter / findEnemy / findEnemyPolicy
    功    能：查询本集成夹具专用开场内容。
    输入参数：对应定义 ID。
    返 回 值：稳定的定义或策略指针；未知 ID 返回 nullptr。
    说    明：继承 B 的其他查询接口，测试不虚构遗物。
   ***************************************************************************/
  const battle::CharacterDefinition* findCharacter(
      battle::CharacterDefinitionId id) const override {
    return id == hero_.id ? &hero_ : nullptr;
  }
  const battle::EnemyDefinition* findEnemy(
      battle::EnemyDefinitionId id) const override {
    return id == enemy_.id ? &enemy_ : nullptr;
  }
  const battle::IEnemyPolicy* findEnemyPolicy(
      battle::EnemyPolicyId id) const override {
    return id == kPolicy ? this : nullptr;
  }

  /***************************************************************************
    函数名称：plan
    功    能：让测试敌人每轮发出一次固定的攻击计划。
    输入参数：决策视图及随机源（不使用）。
    返 回 值：真实核心可执行的敌人计划。
    说    明：只提供规则数据；攻击实际由 A 执行。
   ***************************************************************************/
  battle::EnemyPlan plan(const battle::EnemyDecisionView&,
                         battle::DecisionRandom&) const override {
    return {1, battle::EnemyTargetPolicy::LowestHp, {},
            {battle::PrimitiveEffectSpec{battle::TargetBinding::IntentTargets,
                                         battle::DealDamageSpec{4}}}};
  }

 private:
  battle::CharacterDefinition hero_;
  battle::EnemyDefinition enemy_;
};

/***************************************************************************
  函数名称：MakePlayer
  功    能：将已注册的真实牌组条目组合为可信测试入场数据。
  输入参数：player、deck：席位及永久牌组。
  返 回 值：PlayerSetup。
  说    明：每次调用生成独立记录，永久牌组不含战斗实例编号。
 **************************************************************************/
battle::PlayerSetup MakePlayer(battle::PlayerId player,
                                std::vector<battle::DeckEntry> deck) {
  return {player, kHero, 50, 50, std::move(deck), {}};
}

/***************************************************************************
  函数名称：FindPlayer / FindCard
  功    能：只从公开快照查找对应玩家及其具体手牌。
  输入参数：snapshot、player、definition。
  返 回 值：玩家视图或卡牌视图（值副本）。
  说    明：缺失属于测试失败，不返回可悬空的引用。
 **************************************************************************/
battle::PlayerView FindPlayer(const battle::BattleSnapshot& snapshot,
                               battle::PlayerId player) {
  for (const auto& view : snapshot.players) {
    if (view.player == player) return view;
  }
  throw std::runtime_error("Missing player in public snapshot");
}

battle::CardView FindCard(const battle::BattleSnapshot& snapshot,
                           battle::PlayerId player,
                           battle::CardDefinitionId definition) {
  for (const auto& card : FindPlayer(snapshot, player).hand) {
    if (card.definition == definition) return card;
  }
  throw std::runtime_error("Missing real B card in public hand");
}

/***************************************************************************
  函数名称：CountEvents / CountReceipt
  功    能：统计某类实际事件或特定命令在指定状态的回执。
  输入参数：updates、player、id、state（回执查询）。
  返 回 值：匹配数量。
  说    明：回执按席位与 ID 同时匹配，不将两席位相同 ID 混为一谈。
 **************************************************************************/
template <typename Event>
std::size_t CountEvents(const std::vector<battle::BattleUpdate>& updates) {
  std::size_t count = 0;
  for (const auto& update : updates) {
    if (!update.frame) continue;
    for (const auto& event : update.frame->events) {
      if (std::holds_alternative<Event>(event.data)) ++count;
    }
  }
  return count;
}

std::size_t CountReceipt(const std::vector<battle::BattleUpdate>& updates,
                         battle::PlayerId player, battle::CommandId id,
                         battle::CommandState state = battle::CommandState::Resolved) {
  std::size_t count = 0;
  for (const auto& update : updates) {
    for (const auto& result : update.results) {
      if (result.key.player == player && result.key.id == id && result.state == state) ++count;
    }
  }
  return count;
}

/***************************************************************************
  函数名称：EncodedFrame / EncodedSnapshot / EncodedReceipt
  功    能：用生产 v5 编码核对双端帧、快照以及同席位的重发回执。
  说    明：比较完整公开字段，不替代规则断言。
 **************************************************************************/
std::vector<std::uint8_t> EncodedFrame(const battle::BattleFrame& frame) {
  return protocol::EncodeMessage(protocol::BattleFrameMessage{network::ToProtocol(frame)});
}

std::vector<std::uint8_t> EncodedSnapshot(const battle::BattleSnapshot& snapshot) {
  return protocol::EncodeMessage(protocol::SnapshotResponseMessage{network::ToProtocol(snapshot)});
}

std::vector<std::uint8_t> EncodedReceipt(const battle::CommandResult& result) {
  return protocol::EncodeMessage(protocol::CommandResultMessage{
      network::ToProtocol(result.key.player), network::ToProtocol(result)});
}

/***************************************************************************
  函数名称：OnlyFrame / CheckFrames
  功    能：一次有效操作只发布一帧；双端逐字节一致，事件号连续递增。
  输入参数：host、guest：两端队列；last：上一批事件序号（原地更新）。
  说    明：无新事件的帧也必须保持正确的 lastEvent。
 **************************************************************************/
const battle::BattleFrame& OnlyFrame(const std::vector<battle::BattleUpdate>& updates) {
  const battle::BattleFrame* frame = nullptr;
  for (const auto& update : updates) {
    if (!update.frame) continue;
    Require(!frame, "Duplicate published frame");
    frame = &*update.frame;
  }
  Require(frame, "Missing published frame");
  return *frame;
}

void CheckFrames(const std::vector<battle::BattleUpdate>& host,
                 const std::vector<battle::BattleUpdate>& guest,
                 battle::EventSequence& last) {
  const auto& frame = OnlyFrame(host);
  Require(EncodedFrame(frame) == EncodedFrame(OnlyFrame(guest)), "Host/guest frame bytes differ");
  for (const auto& event : frame.events) {
    Require(event.sequence == ++last && event.battle == frame.snapshot.stamp.battle &&
                event.version == frame.snapshot.stamp.version,
            "Non-contiguous event or wrong battle/version");
  }
  Require(frame.snapshot.lastEvent == last, "Snapshot lastEvent mismatch");
}

/***************************************************************************
  函数名称：ReportStarterReadiness
  功    能：报告 B 的真实初始牌组尚缺失哪些可执行形态。
  输入参数：无。
  返 回 值：无。
  说    明：非正式角色不因此被当作 PASS；缺口属于内容交付项，待团队锁定范围。
 **************************************************************************/
void ReportStarterReadiness() {
  for (const auto pool : {content::CardPool::Ironclad, content::CardPool::Silent,
                          content::CardPool::Ronin}) {
    const auto deck = content::StarterDeck(pool);
    std::set<battle::CardDefinitionId> missing;
    for (const auto& entry : deck) {
      const auto* info = content::FindCardInfo(entry.definition);
      if (!info || !info->CanPlayForm(entry.upgraded)) missing.insert(entry.definition);
    }
    std::cout << "[READINESS] pool=" << static_cast<int>(pool)
              << " starter=" << deck.size() << " missing definitions=" << missing.size();
    for (const auto id : missing) {
      const auto* info = content::FindCardInfo(id);
      if (info) std::cout << " / " << info->name;
    }
    std::cout << '\n';
  }
}

/***************************************************************************
  函数名称：CheckPublishedForms
  功    能：用真实注册表和 BattleSystem 公共入口逐一回归 B 已发布的形态。
  输入参数：无。
  返 回 值：无；失败抛出包含卡牌名称的异常。
  说    明：按形态补齐实际候选牌和队友目标；从静态规格核算回能，空手触发
            另列预期。所有已发布形态都必须收到原命令的最终回执和归堆事件。
 ***************************************************************************/
void CheckPublishedForms() {
  IntegrationRegistry registry(500, 20);
  std::size_t tested = 0;
  std::size_t failed = 0;
  for (const auto& info : content::CardCatalog()) {
    for (const bool upgraded : {false, true}) {
      if (!info.CanPlayForm(upgraded)) continue;
      try {
        const auto* definition = registry.findCard(info.id);
        Require(definition && (!upgraded || definition->upgraded), "Missing released definition");
        const auto& form = upgraded ? *definition->upgraded : definition->base;
        battle::BattleSystem core(registry);
        auto actor = MakePlayer(kHost, {{info.id, upgraded}});
        auto ally = MakePlayer(kGuest, {{kDefend, false}});
        actor.hp = actor.maxHp = 100;
        // 每个请求留一张真实候选；头槌需要先把候选打入弃牌堆。
        std::vector<battle::TargetDomain> choices;
        int gain = info.id == content::CardId(content::CardPool::Colorless, 46) ? (upgraded ? 3 : 2) : 0;
        for (const auto& effect : form.effects) {
          const auto* primitive = std::get_if<battle::PrimitiveEffectSpec>(&effect);
          if (!primitive) continue;
          if (const auto* energy = std::get_if<battle::GainEnergySpec>(&primitive->effect)) {
            Require(primitive->targets == battle::TargetBinding::Actor, "Unexpected energy recipient");
            gain += energy->amount;
          }
          if (const auto* choice = std::get_if<battle::RequestChoiceSpec>(&primitive->effect)) {
            choices.push_back(choice->rule.domain);
            actor.permanentDeck.push_back({kDefend, false});
          }
        }
        const auto started = core.start({battle::BattleId{1}, kSeed, {actor, ally}, {kEnemy}});
        Require(!started.error && !started.update.stopped && started.update.frame,
                "Released form cannot start via public API");
        auto snap = core.snapshot();
        Require(FindPlayer(snap, kHost).energy == 20, "Unexpected starting energy");
        battle::ClientSequence sequence = 1;
        if (!choices.empty() && choices.front() == battle::TargetDomain::OwnDiscard) {
          const auto prep = core.submit(kHost, {snap.stamp, kHost, battle::CommandId{1}, sequence++,
              battle::PlayCardCommand{FindCard(snap, kHost, kDefend).id, {}}});
          Require(!prep.stopped && prep.frame && CountReceipt({prep}, kHost, battle::CommandId{1}) == 1,
                  "Failed to prepare an actual discard");
          snap = core.snapshot();
          Require(FindPlayer(snap, kHost).energy == 19 && FindPlayer(snap, kHost).piles.discard == 1,
                  "Discard setup cost or pile mismatch");
        }
        const auto card = FindCard(snap, kHost, info.id);
        Require(card.upgraded == upgraded && card.energyCost == form.energyCost,
                "Public hand form/cost mismatch");
        std::vector<battle::EntityId> targets;
        if (form.playTargets.domain == battle::TargetDomain::LivingEnemies &&
            form.playTargets.minCount == 1 && form.playTargets.maxCount == 1) {
          targets.push_back(snap.enemies.at(0).combatant.id);
        } else if (form.playTargets.domain == battle::TargetDomain::OtherLivingPlayers &&
                   form.playTargets.minCount == 1 && form.playTargets.maxCount == 1) {
          targets.push_back(FindPlayer(snap, kGuest).combatant.id);
        } else {
          Require(form.playTargets.domain == battle::TargetDomain::None &&
                      form.playTargets.minCount == 0 && form.playTargets.maxCount == 0,
                  "New play target domain needs explicit integration coverage");
        }
        const battle::CommandId play{sequence};
        std::vector<battle::BattleUpdate> updates;
        updates.push_back(core.submit(kHost, {snap.stamp, kHost, play, sequence++,
            battle::PlayCardCommand{card.id, std::move(targets)}}));
        for (const auto domain : choices) {
          const auto waiting = core.snapshot();
          const auto& choice = waiting.pendingChoice;
          Require(!updates.back().stopped && updates.back().frame && choice &&
                      CountReceipt({updates.back()}, kHost, play, battle::CommandState::WaitingForInput) == 1 &&
                      choice->owner == kHost && choice->rule.domain == domain &&
                      !choice->cardOptions.empty() && choice->cardOptions.front().definition == kDefend,
                  "Missing real candidate or waiting receipt");
          const battle::CommandId reply{sequence};
          updates.push_back(core.submit(kHost, {waiting.stamp, kHost, reply, sequence++,
              battle::ChooseCardsCommand{choice->request, {choice->cardOptions.front().id}}}));
          Require(CountReceipt({updates.back()}, kHost, reply) == 1, "Valid choice not accepted");
        }
        const auto& update = updates.back();
        Require(!update.stopped && update.frame && CountReceipt({update}, kHost, play) == 1,
                "Released form did not finish public command");
        const auto after = core.snapshot();
        const auto player = FindPlayer(after, kHost);
        if (info.id == kPrepare || info.id == kSurvivor) {
          const bool top = info.id == kPrepare;
          Require(form.energyCost == 1 && choices.size() == 1 &&
                      player.combatant.block == (top ? 7 : 8) + (upgraded ? 3 : 0) &&
                      player.piles.draw == (top ? 1u : 0u) && player.piles.discard == (top ? 1u : 2u),
                  "Starter choice cost, block or destination mismatch");
        }
        Require(after.stamp.version == snap.stamp.version + updates.size() && !after.pendingChoice &&
                    after.phase == battle::BattlePhase::PlayerAction &&
                    player.energy == FindPlayer(snap, kHost).energy - form.energyCost + gain &&
                    FindPlayer(after, kGuest).energy == 20 &&
                    CountEvents<battle::EnergyGainedEvent>(updates) == (gain ? 1u : 0u) &&
                    CountEvents<battle::ChoiceRequestedEvent>(updates) == choices.size() &&
                    CountEvents<battle::CardPlayedEvent>(updates) == 1 &&
                    std::none_of(player.hand.begin(), player.hand.end(),
                                 [&](const auto& value) { return value.id == card.id; }),
                "Public post-play state or event mismatch");
        bool moved = false;
        for (const auto& event : update.frame->events) {
          if (const auto* move = std::get_if<battle::CardMovedEvent>(&event.data)) {
            if (move->card.id == card.id && move->from == battle::CardZone::Resolving &&
                move->to == (form.exhaustOnPlay ? battle::CardZone::Exhaust : battle::CardZone::Discard)) {
              moved = true;
            }
          }
        }
        Require(moved, "Actual card final move event missing");
        ++tested;
      } catch (const std::exception& e) {
        ++failed;
        std::cerr << "[FAIL] public form " << info.name << (upgraded ? "+" : "")
                  << ": " << e.what() << '\n';
      }
    }
  }
  std::cout << "[PUBLIC FORMS] " << tested << " passed / " << failed << " failed\n";
  Require(tested > 0 && failed == 0, "Released public card form regression failed");
  std::cout << "[PASS] Released real B forms through public BattleSystem\n";
}

/***************************************************************************
  函数名称：CheckLocalAdventure
  功    能：以真实战士初始牌组完成单机胜利、奖励写回及下一场开战。
  输入参数：无。
  返 回 值：无；失败抛异常。
  说    明：弱小测试敌人 6 HP 使任一基础攻击都能胜利，不依赖洗牌具体顺序。
 **************************************************************************/
void CheckLocalAdventure() {
  IntegrationRegistry registry(6);
  const auto deck = content::StarterDeck(content::CardPool::Ironclad);
  Require(deck.size() == 10, "Ironclad starter deck changed; review expected baseline");
  battle::GameState adventure(registry, {MakePlayer(kHost, deck)});
  battle::LocalBattleClient client(registry, kHost);
  const auto setup = adventure.beginBattle(battle::BattleId{1}, kSeed, {kEnemy});
  Require(setup.has_value(), "Local adventure entry rejected");
  const auto started = client.start(*setup);
  Require(!started.error && !started.update.stopped && started.update.frame.has_value(),
          "Local battle start failed");
  auto snap = client.latestSnapshot();
  Require(snap.has_value(), "Initial local snapshot missing");
  const auto player = FindPlayer(*snap, kHost);
  const auto initial_updates = client.pollUpdates();
  Require(snap->stamp.round == 1 && player.energy == 3 && player.hand.size() == 5 &&
              player.piles.draw == 5 && CountEvents<battle::CardDrawnEvent>(initial_updates) == 5,
          "Real starter deck did not enter first round correctly");
  Require(client.pollUpdates().empty(), "Initial queue consumed twice");
  const auto attack = std::find_if(player.hand.begin(), player.hand.end(),
      [](const auto& card) { return card.definition == kStrike || card.definition == kBash; });
  Require(attack != player.hand.end(), "Starter deck must contain a first-hand attack");
  const auto command = client.submit(snap->stamp,
      battle::PlayCardCommand{attack->id, {snap->enemies.at(0).combatant.id}});
  const auto updates = client.pollUpdates();
  snap = client.latestSnapshot();
  Require(snap && snap->outcome == battle::BattleOutcome::Victory &&
              CountReceipt(updates, kHost, command) == 1 &&
              CountEvents<battle::CardPlayedEvent>(updates) == 1 &&
              CountEvents<battle::DamageAppliedEvent>(updates) == 1 &&
              CountEvents<battle::BattleEndedEvent>(updates) == 1,
          "Real starter card did not complete local battle");
  Require(adventure.applyTerminal(*snap) && !adventure.applyTerminal(*snap),
          "Terminal snapshot must be committed exactly once");
  Require(adventure.players().at(0).permanentDeck.size() == deck.size(),
          "Battle mutated permanent deck");
  const std::vector<battle::DeckEntry> offers{{kReward, true}};
  Require(adventure.chooseCardReward(battle::BattleId{1}, kHost, offers, 0) &&
              !adventure.chooseCardReward(battle::BattleId{1}, kHost, offers, 0),
          "Real upgraded B card reward was not idempotent");
  const auto next = adventure.beginBattle(battle::BattleId{2}, kSeed + 1, {kEnemy});
  Require(next && next->players.at(0).permanentDeck.size() == 11 &&
              next->players.at(0).permanentDeck.back().definition == kReward &&
              next->players.at(0).permanentDeck.back().upgraded,
          "Reward is missing from next entry");
  const auto next_start = client.start(*next);
  Require(!next_start.error && !next_start.update.stopped && next_start.update.frame &&
              next_start.update.frame->snapshot.stamp.battle == battle::BattleId{2} &&
              next_start.update.frame->snapshot.stamp.version == 1,
          "Local next battle failed to restart cleanly");
  std::cout << "[PASS] Local: real starter deck -> victory -> reward -> next battle\n";
}

/***************************************************************************
  类型名称：OnlinePair
  功    能：在同一线程驱动真正的房主与访客 TCP 会话，收集双端公开更新。
  说    明：仅一份真实 Core；不直接调用内部动作或伪造任何快照。夹具与会话
            按声明逆序析构，保证策略、冒险恢复回调和内容库生命周期有效。
 **************************************************************************/
class OnlinePair {
 public:
  /***************************************************************************
    函数名称：OnlinePair
    功    能：启动回环监听并建立真实房主与冒险状态。
    输入参数：registry、players：同一内容库及两席位的可信入场记录。
    说    明：用系统分配端口避免端口占用；内容库由调用方保持存活。
   ***************************************************************************/
  OnlinePair(const battle::ContentRegistry& registry, std::vector<battle::PlayerSetup> players)
      : adventure_(registry, protocol::RunId{1}, std::move(players)) {
    std::string error;
    auto listener = network::TcpSocket::Listen("127.0.0.1", 0, 8, &error);
    Require(listener.IsValid(), "Loopback listener failed");
    host_ = std::make_unique<network::HostSession>(std::move(listener), kRoom, "Host",
        std::make_unique<network::BattleCoreAdapter>(registry));
    host_client_ = std::make_unique<network::HostBattleClient>(*host_);
    guest_ = std::make_unique<network::GuestBattleClient>("127.0.0.1", host_->Port(), kRoom, "Guest");
    Require(guest_->Valid() && guest_->StartJoin(), "Guest connection/join failed");
  }

  /***************************************************************************
    函数名称：Start
    功    能：完成真实房间准备、开场与双端首帧验收。
    输入参数：enemy：本次遭遇使用的敌人定义。
    返 回 值：双方已同步的首帧快照。
    说    明：房间 Ready 与战斗 Ready 是两种状态。
   ***************************************************************************/
  battle::BattleSnapshot Start(battle::EnemyDefinitionId enemy) {
    Require(protocol::kProtocolVersion == 5, "Review integration coverage for new wire version");
    Pump([&] { return host_->GuestJoined() && guest_->JoinAccepted(); });
    Require(guest_->SendReady(true) && host_client_->SetLocalReady(true), "Lobby ready failed");
    Pump([&] {
      const auto room = host_->CurrentRoom();
      return room.players.size() == 2 && room.players[0].ready && room.players[1].ready;
    });
    const protocol::BattleSetup expected{protocol::BattleId{100}, kSeed, adventure_.Players(),
                                         {network::ToProtocol(enemy)}};
    Require(adventure_.StartRoomBattle(*host_, expected.battle, protocol::AdventureRoomId{1},
                                       expected.seed, expected.encounter), "Online start failed");
    Pump([&] { return SyncedAfter(0); });
    CheckFrames(host_updates_, guest_updates_, last_);
    const auto snap = Snapshot();
    Require(snap.stamp.version == 1 && snap.stamp.round == 1 && snap.players.size() == 2 &&
                snap.phase == battle::BattlePhase::PlayerAction && !snap.pendingChoice && !snap.outcome &&
                snap.enemies.size() == 1 && snap.enemies.front().intent, "Online initial snapshot invalid");
    const auto& setup = guest_->Session()->CurrentSetup();
    Require(setup && protocol::EncodeMessage(protocol::StartBattleMessage{*setup}) ==
                         protocol::EncodeMessage(protocol::StartBattleMessage{expected}),
            "Guest received different seats, decks, relics or encounter");
    return snap;
  }

  /***************************************************************************
    函数名称：Snapshot / Receipt / Submit / Send
    功    能：核对双端公开快照；只在命令所属席位接收回执。等待与完成各发布
              一帧，非法选择不发布。访客只可在首次收到回执前重发原信封。
   ***************************************************************************/
  battle::BattleSnapshot Snapshot() const {
    const auto a = host_client_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    Require(a && b && EncodedSnapshot(*a) == EncodedSnapshot(*b), "Latest TCP snapshots differ");
    return *a;
  }

  battle::CommandResult Receipt(battle::PlayerId player, battle::CommandId id,
                                std::size_t copies = 1) const {
    const auto& own = player == kHost ? host_updates_ : guest_updates_;
    const auto& other = player == kHost ? guest_updates_ : host_updates_;
    for (const auto& update : other) Require(update.results.empty(), "Receipt leaked to other seat");
    std::optional<battle::CommandResult> receipt;
    for (const auto& update : own) {
      for (const auto& result : update.results) {
        Require(result.key.player == player && result.key.battle == battle::BattleId{100} && result.order,
                "Invalid receipt identity/order");
        if (result.key.id != id) continue;
        Require(copies > 0, "Unexpected duplicate receipt");
        --copies;
        Require(!receipt || EncodedReceipt(*receipt) == EncodedReceipt(result), "Resent receipt changed");
        receipt = result;
      }
    }
    Require(receipt && copies == 0, "Missing command receipt");
    return *receipt;
  }

  battle::CommandResult Submit(battle::PlayerId player, battle::BattleCommand command,
                               battle::CommandState state, bool resend = false) {
    const auto before = Snapshot();
    host_updates_.clear();
    guest_updates_.clear();
    battle::IBattleClient& port = player == kHost
        ? static_cast<battle::IBattleClient&>(*host_client_)
        : static_cast<battle::IBattleClient&>(*guest_);
    const auto id = port.submit(before.stamp, std::move(command));
    Require(id != battle::CommandId{0}, "Client did not accept local submission");
    if (resend) {
      Require(player == kGuest && guest_->Resend(network::ToProtocol(id)), "Guest resend failed");
    }
    const auto& own = player == kHost ? host_updates_ : guest_updates_;
    const auto copies = resend ? 2u : 1u;
    const bool rejected = state == battle::CommandState::Rejected;
    Pump([&] { return (rejected || SyncedAfter(before.stamp.version)) &&
                        CountReceipt(own, player, id, state) >= copies; });
    const auto result = Receipt(player, id, copies);
    const auto after = Snapshot();
    Require(result.version == after.stamp.version && result.state == state &&
                result.error == (rejected ? battle::CommandError::InvalidChoice : battle::CommandError::None),
            "Wrong command result or version");
    if (rejected) {
      CheckUnchanged(before);
    } else {
      Require(after.stamp.version == before.stamp.version + 1, "Command advanced more than once");
      CheckFrames(host_updates_, guest_updates_, last_);
    }
    return result;
  }

  battle::BattleSnapshot Send(battle::PlayerId player, battle::BattleCommand command) {
    Submit(player, std::move(command), battle::CommandState::Resolved);
    return Snapshot();
  }

  // 房主可重发已回执的命令；恢复后重发原出牌必须命中已刷新的最终回执。
  void ReplayHost(const battle::CommandResult& expected) {
    const auto before = Snapshot();
    host_updates_.clear();
    guest_updates_.clear();
    Require(host_client_->Resend(expected.key.id), "Host resend failed");
    Pump([&] { return CountReceipt(host_updates_, kHost, expected.key.id, expected.state) == 1; });
    Require(EncodedReceipt(Receipt(kHost, expected.key.id)) == EncodedReceipt(expected),
            "Host replay returned a stale receipt");
    CheckUnchanged(before);
  }

  /***************************************************************************
    函数名称：Play / CountHostEvents
    功    能：从当前公开手牌确定实例 ID 并出牌；查询最近一次操作的事件。
    输入参数：player、definition、enemy（Play）。
    返 回 值：操作后的快照 / 对应事件数。
    说    明：实际目标 ID 从快照读取，不能使用卡牌定义 ID 替代实例 ID。
   ***************************************************************************/
  battle::BattleSnapshot Play(battle::PlayerId player,
                               battle::CardDefinitionId definition, bool enemy) {
    const auto snap = Snapshot();
    std::vector<battle::EntityId> targets;
    if (enemy) targets.push_back(snap.enemies.at(0).combatant.id);
    return Send(player, battle::PlayCardCommand{FindCard(snap, player, definition).id,
                                                 std::move(targets)});
  }
  template <typename Event>
  std::size_t CountHostEvents() const { return CountEvents<Event>(host_updates_); }

  const std::vector<battle::BattleEvent>& Events() const { return OnlyFrame(host_updates_).events; }

  /***************************************************************************
    函数名称：Settle
    功    能：通过 D 的 HostAdventure 提交真实终局与一次性奖励。
    输入参数：snapshot：实际房主终局。
    返 回 值：无。
    说    明：这验证房主奖励写回；不声称访客已经具备远程选奖励消息。
   ***************************************************************************/
  void Settle(const battle::BattleSnapshot& snapshot) {
    Require(adventure_.ApplyTerminal(snapshot) && !adventure_.ApplyTerminal(snapshot),
            "Online terminal not idempotent");
    const std::vector<battle::DeckEntry> offers{{kReward, true}};
    Require(adventure_.ChooseReward(protocol::BattleId{100}, protocol::kHostPlayer, offers, 0) &&
                !adventure_.ChooseReward(protocol::BattleId{100}, protocol::kHostPlayer, offers, 0) &&
                adventure_.ChooseReward(protocol::BattleId{100}, protocol::kGuestPlayer, offers, std::nullopt),
            "Online host reward writeback failed");
    const auto players = adventure_.Players();
    Require(players.at(0).permanentDeck.size() == 4 && players.at(1).permanentDeck.size() == 2 &&
                players.at(0).permanentDeck.back().definition == network::ToProtocol(kReward) &&
                players.at(0).permanentDeck.back().upgraded && adventure_.CompletedRooms().size() == 1,
            "Online adventure permanent records wrong");
  }

 private:
  /***************************************************************************
    函数名称：SyncedAfter / Pump
    功    能：等待两端推进至相同新版本，反复执行真正的非阻塞网络轮询。
    输入参数：previous：旧版本；done：完成条件。
    返 回 值：是否完成 / 无（超时抛异常）。
    说    明：每次最多等待 4 秒；诊断输出网络层错误和回执错误码。
   ***************************************************************************/
  void CheckUnchanged(const battle::BattleSnapshot& before) const {
    for (const auto& update : host_updates_) Require(!update.frame, "Unexpected host frame");
    for (const auto& update : guest_updates_) Require(!update.frame, "Unexpected guest frame");
    Require(EncodedSnapshot(Snapshot()) == EncodedSnapshot(before), "Rejected/replayed command mutated state");
  }

  bool SyncedAfter(battle::BattleVersion previous) const {
    const auto a = host_client_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    return a && b && a->stamp.battle == battle::BattleId{100} &&
           b->stamp.battle == a->stamp.battle && a->stamp.version > previous &&
           b->stamp.version == a->stamp.version;
  }

  template <typename Predicate>
  void Pump(Predicate done) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    do {
      host_client_->Poll();
      guest_->Poll();
      for (auto& u : host_client_->pollUpdates()) host_updates_.push_back(std::move(u));
      for (auto& u : guest_->pollUpdates()) guest_updates_.push_back(std::move(u));
      for (const auto& u : host_updates_) Require(!u.stopped, "Host technical stop");
      for (const auto& u : guest_updates_) Require(!u.stopped, "Guest technical stop");
      if (done()) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    std::cerr << "Host: " << host_->LastError() << " Guest: " << guest_->LastError() << '\n';
    for (const auto& u : host_updates_) for (const auto& r : u.results)
      std::cerr << "Host receipt error=" << static_cast<int>(r.error) << '\n';
    for (const auto& u : guest_updates_) for (const auto& r : u.results)
      std::cerr << "Guest receipt error=" << static_cast<int>(r.error) << '\n';
    throw std::runtime_error("Timed out waiting for matching real TCP frames/receipts");
  }

  network::HostAdventure adventure_;
  std::unique_ptr<network::HostSession> host_;
  std::unique_ptr<network::HostBattleClient> host_client_;
  std::unique_ptr<network::GuestBattleClient> guest_;
  std::vector<battle::BattleUpdate> host_updates_;
  std::vector<battle::BattleUpdate> guest_updates_;
  battle::EventSequence last_ = 0;
};

/***************************************************************************
  函数名称：CheckOnlineRealCards
  功    能：在实际 TCP 两端执行 B 的攻击、升级、格挡、中毒及动态规则并胜利。
  输入参数：无。
  返 回 值：无。
  说    明：数值来自当前 B 的卡牌实现；若后续改平衡或双人倍率，应同步更新预期。
 **************************************************************************/
void CheckOnlineRealCards() {
  IntegrationRegistry registry(25);
  OnlinePair pair(registry,
      {MakePlayer(kHost, {{kStrike, true}, {kDefend, false}, {kBodySlam, false}}),
       MakePlayer(kGuest, {{kPoison, false}, {kGuestStrike, false}})});
  auto snap = pair.Start(kEnemy);
  Require(pair.CountHostEvents<battle::CardDrawnEvent>() == 5 &&
              FindPlayer(snap, kHost).hand.size() == 3 && FindPlayer(snap, kGuest).hand.size() == 2,
          "Initial actual card draws differ from deck count");
  std::cout << "[PASS] TCP: both seats start with actual B cards and initial events\n";
  snap = pair.Play(kHost, kStrike, true);
  Require(snap.enemies.at(0).combatant.hp == 16 && FindPlayer(snap, kHost).energy == 2 &&
              FindPlayer(snap, kGuest).energy == 3 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 1,
          "Upgraded real strike / independent energy mismatch");
  snap = pair.Play(kGuest, kPoison, true);
  const auto& statuses = snap.enemies.at(0).combatant.statuses;
  Require(snap.enemies.at(0).combatant.hp == 10 && FindPlayer(snap, kGuest).energy == 2 &&
              std::any_of(statuses.begin(), statuses.end(), [](const auto& s) {
                return s.type == battle::kPoisonStatus && s.stacks == 3;
              }) && pair.CountHostEvents<battle::StatusChangedEvent>() == 1,
          "Actual B poison card or network status mismatch");
  snap = pair.Play(kHost, kDefend, false);
  Require(FindPlayer(snap, kHost).combatant.block == 5 && FindPlayer(snap, kGuest).combatant.block == 0,
          "Real defend changed wrong player or block amount");
  snap = pair.Play(kHost, kBodySlam, true);
  Require(snap.enemies.at(0).combatant.hp == 5 && FindPlayer(snap, kHost).energy == 0 &&
              FindPlayer(snap, kHost).combatant.block == 5,
          "B custom rule did not read actual runtime block");
  std::cout << "[PASS] TCP: upgraded strike, poison, defend and dynamic BlockDamage match on both ends\n";
  // 保留一个真实攻击给访客，先核对跨席位 Ready 与撤销，再完成战斗。
  snap = pair.Send(kHost, battle::EndTurnCommand{});
  Require(FindPlayer(snap, kHost).ready && !FindPlayer(snap, kGuest).ready && snap.stamp.round == 1,
          "First Ready incorrectly advanced round");
  snap = pair.Send(kHost, battle::CancelEndTurnCommand{});
  Require(!FindPlayer(snap, kHost).ready && snap.stamp.round == 1, "Cancel Ready failed");
  snap = pair.Play(kGuest, kGuestStrike, true);
  Require(snap.outcome == battle::BattleOutcome::Victory &&
              snap.enemies.at(0).combatant.hp == 0 &&
              pair.CountHostEvents<battle::BattleEndedEvent>() == 1,
          "Real visitor attack did not publish terminal victory");
  pair.Settle(snap);
  std::cout << "[PASS] TCP: Ready/cancel, real visitor lethal, terminal and host reward writeback\n";
}

/***************************************************************************
  函数名称：CheckStarterChoice
  功    能：检查本人手牌选择、拒绝、恢复及重发。返回实际移出的卡牌实例。
  说    明：房主重发已完成的原出牌；访客在收到回执前重发出牌和选牌。
 **************************************************************************/
battle::CardInstanceId CheckStarterChoice(OnlinePair& pair, battle::PlayerId owner,
                                          battle::CardDefinitionId definition, int block,
                                          battle::CardZone destination) {
  using State = battle::CommandState;
  const auto other = owner == kHost ? kGuest : kHost;
  const auto before = pair.Snapshot();
  const auto card = FindCard(before, owner, definition);
  const auto play = pair.Submit(owner, battle::PlayCardCommand{card.id, {}},
                                State::WaitingForInput, owner == kGuest);
  const auto waiting = pair.Snapshot();
  const auto actor = FindPlayer(waiting, owner);
  const auto& choice = waiting.pendingChoice;
  Require(choice && play.pendingChoice == choice->request && choice->owner == owner &&
              choice->rule.domain == battle::TargetDomain::OwnHand && choice->rule.minCount == 1 &&
              choice->rule.maxCount == 1 && choice->options.size() == actor.hand.size() &&
              choice->cardOptions.size() == actor.hand.size() && !actor.hand.empty() &&
              actor.hand.size() + 1 == FindPlayer(before, owner).hand.size() &&
              card.energyCost == 1 && actor.energy == 2 && actor.combatant.block == block &&
              pair.CountHostEvents<battle::CardPlayedEvent>() == 1 &&
              pair.CountHostEvents<battle::ChoiceRequestedEvent>() == 1,
          "Starter play did not pause with the right cost, block and hand");
  for (std::size_t i = 0; i < actor.hand.size(); ++i) {
    const auto& option = choice->cardOptions[i];
    const auto& hand = actor.hand[i];
    Require(std::get<battle::CardInstanceId>(choice->options[i]) == hand.id && hand.id != card.id &&
                option.id == hand.id && option.definition == hand.definition &&
                option.energyCost == hand.energyCost && option.upgraded == hand.upgraded,
            "v5 choice options differ from owner's remaining hand");
  }
  const auto selected = choice->cardOptions.back().id;
  const battle::ChooseCardsCommand answer{choice->request, {selected}};
  pair.Submit(other, answer, State::Rejected);
  const auto invalid = pair.Submit(owner, battle::ChooseCardsCommand{
      choice->request, {FindPlayer(waiting, other).hand.at(0).id}}, State::Rejected);
  const auto reply = pair.Submit(owner, answer, State::Resolved, owner == kGuest);
  const auto original = pair.Receipt(owner, play.key.id);
  Require(original.state == State::Resolved && original.error == battle::CommandError::None &&
              original.order == play.order && original.version == reply.version &&
              !original.pendingChoice && !reply.pendingChoice &&
              invalid.nextExpectedSequence == play.nextExpectedSequence + 1 &&
              reply.nextExpectedSequence == invalid.nextExpectedSequence + 1 &&
              original.nextExpectedSequence == reply.nextExpectedSequence,
          "Selection did not resolve both commands exactly once");
  const auto after = pair.Snapshot();
  const auto player = FindPlayer(after, owner);
  Require(!after.pendingChoice && after.phase == battle::BattlePhase::PlayerAction &&
              after.stamp.round == 1 && player.energy == 2 && player.combatant.block == block &&
              player.hand.size() + 1 == actor.hand.size() &&
              std::none_of(player.hand.begin(), player.hand.end(),
                           [&](const auto& c) { return c.id == selected || c.id == card.id; }) &&
              pair.CountHostEvents<battle::CardPlayedEvent>() == 0 &&
              pair.CountHostEvents<battle::CardMovedEvent>() == 2,
          "Selection charged twice or failed to resume play");
  const auto moved = [&](battle::CardInstanceId id, battle::CardZone from, battle::CardZone to) {
    return std::any_of(pair.Events().begin(), pair.Events().end(), [&](const auto& event) {
      const auto* move = std::get_if<battle::CardMovedEvent>(&event.data);
      return move && move->player == owner && move->card.id == id && move->from == from && move->to == to;
    });
  };
  Require(moved(selected, battle::CardZone::Hand, destination) &&
              moved(card.id, battle::CardZone::Resolving, battle::CardZone::Discard),
          "Wrong selected instance or final card zone");
  if (owner == kHost) pair.ReplayHost(original);
  return selected;
}

/***************************************************************************
  函数名称：CheckOnlineStarters
  功    能：三名正式角色中选择猎手、浪人，使用完整初始牌组和初始遗物。
  说    明：种子 2026 首轮能同时抽到生存者和预备。由下一轮首抽核对置顶。
 **************************************************************************/
void CheckOnlineStarters() {
  const auto& registry = content::BattleContent();
  for (const auto& hero : content::Characters()) {
    Require(registry.findCharacter(hero.id) && hero.startingGold == 99, "Incomplete character roster");
  }
  const auto* beetle = content::FindMonster(101);
  Require(beetle, "Missing official opening monster");
  OnlinePair pair(registry, {
      std::get<battle::PlayerSetup>(content::NewPlayer(kHost, content::kSilentCharacter)),
      std::get<battle::PlayerSetup>(content::NewPlayer(kGuest, content::kRoninCharacter))});
  const auto start = pair.Start(beetle->duo.id);
  const auto hunter = FindPlayer(start, kHost);
  const auto ronin = FindPlayer(start, kGuest);
  Require(hunter.combatant.hp == 70 && hunter.combatant.maxHp == 70 && hunter.energy == 3 &&
              hunter.hand.size() == 7 && hunter.piles.draw == 5 && ronin.combatant.hp == 75 &&
              ronin.combatant.maxHp == 75 && ronin.energy == 3 && ronin.hand.size() == 5 &&
              ronin.piles.draw == 5 && pair.CountHostEvents<battle::CardDrawnEvent>() == 12 &&
              start.enemies.front().combatant.hp == beetle->duo.maxHp,
          "Official Silent/Ronin entry, deck sizes or starter relics incorrect");
  CheckStarterChoice(pair, kHost, kSurvivor, 8, battle::CardZone::Discard);
  const auto top = CheckStarterChoice(pair, kGuest, kPrepare, 7, battle::CardZone::Draw);
  const auto ready = pair.Send(kHost, battle::EndTurnCommand{});
  Require(FindPlayer(ready, kHost).piles.discard == 2 && FindPlayer(ready, kHost).piles.draw == 5 &&
              FindPlayer(ready, kGuest).piles.discard == 1 && FindPlayer(ready, kGuest).piles.draw == 6,
          "Starter selections changed the wrong pile");
  const auto next = pair.Send(kGuest, battle::EndTurnCommand{});
  const auto guest = FindPlayer(next, kGuest);
  Require(next.stamp.round == 2 && FindPlayer(next, kHost).hand.size() == 5 &&
              guest.combatant.hp == 75 && guest.hand.size() == 6 && guest.hand.front().id == top &&
              pair.CountHostEvents<battle::CardDrawnEvent>() == 11,
          "Wrong draw order, repeated Snake Ring or missing Mind's Eye draw");
  std::cout << "[PASS] TCP v5: official Silent/Ronin choices, rejects, replay, resume and next draw\n";
}

/***************************************************************************
  函数名称：CheckOnlineHistory
  功    能：从真实开场抽牌、付血和消耗事件验证两席位的计数互不污染。
  说    明：访客重发同一出牌命令只应结算一次；使用正式角色及固定测试牌组。
 **************************************************************************/
void CheckOnlineHistory() {
  constexpr auto murder = content::CardId(content::CardPool::Silent, 303);
  constexpr auto offering = content::CardId(content::CardPool::Ironclad, 313);
  constexpr auto spite = content::CardId(content::CardPool::Ironclad, 210);
  constexpr auto eye = content::CardId(content::CardPool::Ironclad, 220);
  auto hunter = std::get<battle::PlayerSetup>(content::NewPlayer(kGuest, content::kSilentCharacter));
  auto warrior = std::get<battle::PlayerSetup>(content::NewPlayer(kHost, content::kIroncladCharacter));
  hunter.permanentDeck.assign(7, {murder, true});
  warrior.permanentDeck = {{offering, false}, {spite, true}, {eye, false}};
  OnlinePair pair(content::BattleContent(), {warrior, hunter});
  const auto start = pair.Start(content::DragonDefinition(2)->id);
  const auto target = start.enemies.front().combatant.id;
  const auto hp = start.enemies.front().combatant.hp;
  pair.Play(kHost, offering, false);
  pair.Play(kHost, eye, false);
  const auto before = pair.Play(kHost, spite, true);
  Require(before.enemies.front().combatant.hp == hp - 15 &&
              FindPlayer(before, kHost).combatant.block == 16 &&
              FindPlayer(before, kGuest).hand.size() == 7, "Host round histories incorrect");
  pair.Submit(kGuest, battle::PlayCardCommand{FindCard(before, kGuest, murder).id, {target}},
              battle::CommandState::Resolved, true);
  const auto after = pair.Snapshot();
  Require(after.enemies.front().combatant.hp == hp - 15 - 8 &&
              FindPlayer(after, kGuest).energy == 1 && FindPlayer(after, kGuest).piles.discard == 1 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 1,
          "Guest draw history, cost or duplicate command handling incorrect");
  std::cout << "[PASS] TCP v5: per-seat draw, HP loss and exhaust histories, guest replay\n";
}

/***************************************************************************
  函数名称：CheckOnlineDragon
  功    能：以正式卡牌在同场打穿双人巨龙两条生命；转阶段的访客命令重发一次。
  说    明：仅此场使用定制永久牌组。七张绊倒叠 14 易伤，三张熔融之拳翻至
            112，欺凌+ 单次造成 510 伤害；不替换敌人、策略或伤害数值。
 **************************************************************************/
void CheckOnlineDragon() {
  constexpr auto trip = content::CardId(content::CardPool::Colorless, 28);
  constexpr auto fist = content::CardId(content::CardPool::Ironclad, 107);
  constexpr auto bully = content::CardId(content::CardPool::Ironclad, 203);
  const auto* dragon = content::DragonDefinition(2);
  Require(dragon && dragon->maxHp == 500 && dragon->secondPhaseHp == 500, "Wrong duo dragon definition");
  auto hunter = std::get<battle::PlayerSetup>(content::NewPlayer(kHost, content::kSilentCharacter));
  auto warrior = std::get<battle::PlayerSetup>(content::NewPlayer(kGuest, content::kIroncladCharacter));
  hunter.permanentDeck.assign(7, {trip, false});
  warrior.permanentDeck = {{fist, true}, {fist, true}, {fist, true}, {bully, true}, {bully, true}};
  OnlinePair pair(content::BattleContent(), {hunter, warrior});
  const auto start = pair.Start(dragon->id);
  const auto& first = start.enemies.front();
  Require(first.phase == 1 && first.combatant.hp == 500 && first.combatant.maxHp == 500 &&
              first.intent->moveId == static_cast<std::uint32_t>(content::DragonMove::G1),
          "Missing dragon first life or opening intent");
  for (int i = 0; i < 7; ++i) pair.Play(kHost, trip, true);
  for (int i = 0; i < 3; ++i) pair.Play(kGuest, fist, true);
  const auto before = pair.Snapshot();
  Require(before.enemies.front().combatant.hp == 437, "Wrong pre-transition damage");
  pair.Submit(kGuest, battle::PlayCardCommand{FindCard(before, kGuest, bully).id, {first.combatant.id}},
              battle::CommandState::Resolved, true);
  const auto second = pair.Snapshot();
  const auto& enemy = second.enemies.front();
  Require(second.stamp.battle == start.stamp.battle && second.stamp.round == start.stamp.round &&
              !second.outcome && second.phase == battle::BattlePhase::PlayerAction &&
              enemy.phase == 2 && enemy.combatant.id == first.combatant.id &&
              enemy.combatant.hp == 500 && enemy.combatant.maxHp == 500 && enemy.intent &&
              enemy.intent->moveId == static_cast<std::uint32_t>(content::DragonMove::W1) &&
              pair.CountHostEvents<battle::EnemyPhaseChangedEvent>() == 1 &&
              pair.CountHostEvents<battle::EnemyDiedEvent>() == 0 &&
              pair.CountHostEvents<battle::BattleEndedEvent>() == 0,
          "Dragon phase change restarted battle, carried over damage or ended battle early");
  for (const auto& event : pair.Events()) {
    if (const auto* phase = std::get_if<battle::EnemyPhaseChangedEvent>(&event.data)) {
      Require(phase->enemy == enemy.combatant.id && phase->phase == 2 &&
                  phase->hp == 500 && phase->maxHp == 500, "Wrong v5 phase event payload");
    }
  }
  pair.Send(kHost, battle::EndTurnCommand{});
  const auto next = pair.Send(kGuest, battle::EndTurnCommand{});
  Require(next.stamp.round == 2 && next.enemies.front().intent &&
              next.enemies.front().intent->moveId == static_cast<std::uint32_t>(content::DragonMove::W2) &&
              FindPlayer(next, kHost).combatant.hp == 30 && FindPlayer(next, kGuest).combatant.hp == 40 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 2,
          "W1 did not hit each seat once before advancing to W2");
  // 一轮后剩 111 易伤，战士已虚弱；两张欺凌+ 各打 379，第一张不应致死。
  const auto hit = pair.Play(kGuest, bully, true);
  Require(!hit.outcome && hit.enemies.front().combatant.hp == 121, "Wrong phase-two damage");
  const auto end = pair.Play(kGuest, bully, true);
  Require(end.outcome == battle::BattleOutcome::Victory && end.enemies.front().phase == 2 &&
              end.enemies.front().combatant.id == first.combatant.id && end.enemies.front().combatant.hp == 0 &&
              pair.CountHostEvents<battle::EnemyPhaseChangedEvent>() == 0 &&
              pair.CountHostEvents<battle::EnemyDiedEvent>() == 1 &&
              pair.CountHostEvents<battle::BattleEndedEvent>() == 1,
          "Second dragon life must finish exactly once");
  std::cout << "[PASS] TCP v5: official duo dragon 500 + 500, same entity, replay and victory\n";
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行独立集成场景并返回 CTest 需要的真实退出状态。
  输入参数：无。
  返 回 值：所有场景通过为 0，否则 1。
  说    明：一个场景失败不阻止另一场景；准备度报告不冒充测试通过。
 **************************************************************************/
int main() {
  bool ok = true;
  try { ReportStarterReadiness(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] readiness: " << e.what() << '\n'; ok = false; }
  try { CheckPublishedForms(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] forms: " << e.what() << '\n'; ok = false; }
  try { CheckLocalAdventure(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] local: " << e.what() << '\n'; ok = false; }
  try { CheckOnlineRealCards(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] TCP: " << e.what() << '\n'; ok = false; }
  try { CheckOnlineStarters(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] TCP starters: " << e.what() << '\n'; ok = false; }
  try { CheckOnlineHistory(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] TCP history: " << e.what() << '\n'; ok = false; }
  try { CheckOnlineDragon(); }
  catch (const std::exception& e) { std::cerr << "[FAIL] TCP dragon: " << e.what() << '\n'; ok = false; }
  return ok ? 0 : 1;
}
