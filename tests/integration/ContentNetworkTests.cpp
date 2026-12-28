/***************************************************************************
  文件名称：ContentNetworkTests.cpp
  功    能：验证内容网络相关的行为和边界条件。
  调用关系：独立CTest目标cts_content_network_tests；不接触内部BattleState。
  说    明：单牌回归和数值基线使用受控夹具。角色选牌与巨龙战直接使用正式BattleContent()；
            只在回环地址启动房主，不创建第二份访客战斗。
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
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "Common/BattleFacadeAdapter.h"
#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/StageBoss.h"
#include "Core/Contracts/GameState.h"
#include "Core/Contracts/LocalBattleClient.h"
#include "Core/Contracts/StatusIds.h"
#include "Integration/OnlineBattleView.h"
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
// 保留测试属性，生成效果使用真实卡牌和药水池。
constexpr auto kHero = content::kIroncladCharacter;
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
constexpr auto kShiv = content::CardId(content::CardPool::Special, 2);
constexpr auto kExhaustSkill = content::CardId(content::CardPool::Ronin, 210);
constexpr auto kGaze = content::CardId(content::CardPool::Special, 6);
constexpr auto kSample = content::CardId(content::CardPool::Colorless, 48);
constexpr auto kDiscovery = content::CardId(content::CardPool::Colorless, 2);
constexpr auto kEntropy = content::CardId(content::CardPool::Colorless, 60);
constexpr auto kFeintPower = content::CardId(content::CardPool::Ronin, 227);
constexpr auto kPlan = content::CardId(content::CardPool::Colorless, 23);
constexpr auto kMidnight = content::CardId(content::CardPool::Ironclad, 404);
constexpr auto kTrap = content::CardId(content::CardPool::Silent, 310);
constexpr auto kFan = content::CardId(content::CardPool::Silent, 320);
constexpr auto kRandomAim = content::CardId(content::CardPool::Ronin, 309);
constexpr protocol::RoomId kRoom{501};
constexpr std::uint64_t kSeed = 2026;
constexpr int kFormEnergy = 20;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：断言与说明。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：IntegrationRegistry
  功    能：继承真实B卡牌和自定义规则，提供固定数值供基线测试使用。
  说    明：不覆盖findCard/findRule；无测试专用卡牌、无替身BattleSystem。
 ***************************************************************************/
class IntegrationRegistry final : public content::CardRegistry,
                                  public battle::IEnemyPolicy {
 public:
  /***************************************************************************
    函数名称：IntegrationRegistry
    功    能：建立固定基础属性与可预测敌人生命值。
    输入参数：enemy_hp：测试敌人的初始生命值；energy：夹具初始能量，默认为 3。
    返 回 值：无。
    说    明：角色采用固定50HP、默认3能量、5抽牌；不是B的正式角色配置。
   ***************************************************************************/
  explicit IntegrationRegistry(int enemy_hp, int energy = 3)
      : hero_{kHero,
              50,
              energy,
              5,
              content::StarterDeck(content::CardPool::Ironclad),
              {}},
        enemy_{kEnemy, enemy_hp, kPolicy} {}

  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const battle::CharacterDefinition* findCharacter(
      battle::CharacterDefinitionId id) const override {
    return id == hero_.id ? &hero_ : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const battle::EnemyDefinition* findEnemy(
      battle::EnemyDefinitionId id) const override {
    return id == enemy_.id ? &enemy_ : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const battle::IEnemyPolicy* findEnemyPolicy(
      battle::EnemyPolicyId id) const override {
    return id == kPolicy ? this : nullptr;
  }

  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  battle::EnemyPlan plan(const battle::EnemyDecisionView&,
                         battle::DecisionRandom&) const override {
    return {1,
            battle::EnemyTargetPolicy::LowestHp,
            {},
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
  输入参数：player：玩家身份；deck：席位及永久牌组。
  返 回 值：PlayerSetup。
  说    明：每次调用生成独立记录，永久牌组不含战斗实例编号。
 ***************************************************************************/
battle::PlayerSetup MakePlayer(battle::PlayerId player,
                               std::vector<battle::DeckEntry> deck) {
  return {player, kHero, 50, 50, std::move(deck), {}};
}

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
  throw std::runtime_error("Missing player in public snapshot");
}

/***************************************************************************
  函数名称：FindCard
  功    能：计算卡牌控件中的查找牌。
  输入参数：snapshot：已发布的战斗状态快照；player：玩家身份；definition：卡牌定义编号。
  返 回 值：供界面读取的卡牌视图。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
battle::CardView FindCard(const battle::BattleSnapshot& snapshot,
                          battle::PlayerId player,
                          battle::CardDefinitionId definition) {
  for (const auto& card : FindPlayer(snapshot, player).hand) {
    if (card.definition == definition) return card;
  }
  throw std::runtime_error("Missing real B card in public hand");
}

/***************************************************************************
  函数名称：CountEvents
  功    能：取得数量事件。
  输入参数：updates：待处理的更新列表。
  返 回 值：数量事件。
  说    明：供内容网络相关用例使用。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：CountReceipt
  功    能：取得数量回执。
  输入参数：updates：待处理的更新列表；player：玩家身份；id：待定位的命令编号；state：命令状态的当前状态，
            默认为 battle::CommandState::Resolved。
  返 回 值：数量回执。
  说    明：供内容网络相关用例使用。
 ***************************************************************************/
std::size_t CountReceipt(
    const std::vector<battle::BattleUpdate>& updates, battle::PlayerId player,
    battle::CommandId id,
    battle::CommandState state = battle::CommandState::Resolved) {
  std::size_t count = 0;
  for (const auto& update : updates) {
    for (const auto& result : update.results) {
      if (result.key.player == player && result.key.id == id &&
          result.state == state)
        ++count;
    }
  }
  return count;
}

/***************************************************************************
  函数名称：EncodedFrame
  功    能：编码后的状态帧。
  输入参数：frame：当前状态帧。
  返 回 值：字节列表。
  说    明：处理过程中调用 protocol::EncodeMessage、network::ToProtocol。
 ***************************************************************************/
std::vector<std::uint8_t> EncodedFrame(const battle::BattleFrame& frame) {
  return protocol::EncodeMessage(
      protocol::BattleFrameMessage{network::ToProtocol(frame)});
}

/***************************************************************************
  函数名称：EncodedSnapshot
  功    能：编码后的快照。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：字节列表。
  说    明：处理过程中调用 protocol::EncodeMessage、network::ToProtocol。
 ***************************************************************************/
std::vector<std::uint8_t> EncodedSnapshot(
    const battle::BattleSnapshot& snapshot) {
  return protocol::EncodeMessage(
      protocol::SnapshotResponseMessage{network::ToProtocol(snapshot)});
}

/***************************************************************************
  函数名称：EncodedReceipt
  功    能：编码后的回执。
  输入参数：result：上一步的处理结果。
  返 回 值：字节列表。
  说    明：处理过程中调用 protocol::EncodeMessage、network::ToProtocol。
 ***************************************************************************/
std::vector<std::uint8_t> EncodedReceipt(const battle::CommandResult& result) {
  return protocol::EncodeMessage(protocol::CommandResultMessage{
      network::ToProtocol(result.key.player), network::ToProtocol(result)});
}

/***************************************************************************
  函数名称：OnlyFrame
  功    能：取得仅状态帧。
  输入参数：updates：待处理的更新列表。
  返 回 值：战斗帧的引用。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
const battle::BattleFrame& OnlyFrame(
    const std::vector<battle::BattleUpdate>& updates) {
  const battle::BattleFrame* frame = nullptr;
  for (const auto& update : updates) {
    if (!update.frame) continue;
    Require(!frame, "Duplicate published frame");
    frame = &*update.frame;
  }
  Require(frame, "Missing published frame");
  return *frame;
}

/***************************************************************************
  函数名称：PublicChoice
  功    能：公开选择。
  输入参数：choice：本次选择。
  返 回 值：无。
  说    明：供内容网络相关用例使用。
 ***************************************************************************/
void PublicChoice(battle::ChoiceView& choice) {
  choice.cardOptions.clear();
  choice.options.erase(
      std::remove_if(choice.options.begin(), choice.options.end(),
                     [](const auto& option) {
                       return std::holds_alternative<battle::CardInstanceId>(
                           option);
                     }),
      choice.options.end());
}

/***************************************************************************
  函数名称：PublicSnapshot
  功    能：取得公开快照。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：当前发布状态的快照副本。
  说    明：以 snapshot 为依据。
 ***************************************************************************/
battle::BattleSnapshot PublicSnapshot(battle::BattleSnapshot snapshot) {
  if (snapshot.pendingChoice) PublicChoice(*snapshot.pendingChoice);
  return snapshot;
}

/***************************************************************************
  函数名称：PublicFrame
  功    能：取得公开状态帧。
  输入参数：frame：当前状态帧。
  返 回 值：战斗帧。
  说    明：处理过程中调用 PublicSnapshot、PublicChoice。
 ***************************************************************************/
battle::BattleFrame PublicFrame(battle::BattleFrame frame) {
  frame.snapshot = PublicSnapshot(std::move(frame.snapshot));
  for (auto& event : frame.events) {
    if (auto* choice = std::get_if<battle::ChoiceRequestedEvent>(&event.data))
      PublicChoice(choice->choice);
  }
  return frame;
}

/***************************************************************************
  函数名称：CheckFrames
  功    能：验证帧的行为。
  输入参数：host：房主；guest：访客；last：上一次。
  返 回 值：无。
  说    明：处理过程中调用 OnlyFrame、Require、EncodedFrame。
 ***************************************************************************/
void CheckFrames(const std::vector<battle::BattleUpdate>& host,
                 const std::vector<battle::BattleUpdate>& guest,
                 battle::EventSequence& last) {
  const auto& frame = OnlyFrame(host);
  Require(EncodedFrame(PublicFrame(frame)) ==
              EncodedFrame(PublicFrame(OnlyFrame(guest))),
          "Host/guest public frame bytes differ");
  for (const auto& event : frame.events) {
    Require(event.sequence == ++last &&
                event.battle == frame.snapshot.stamp.battle &&
                event.version == frame.snapshot.stamp.version,
            "Non-contiguous event or wrong battle/version");
  }
  Require(frame.snapshot.lastEvent == last, "Snapshot lastEvent mismatch");
}

/***************************************************************************
  函数名称：ReportStarterReadiness
  功    能：报告B的真实初始牌组尚缺失哪些可执行形态。
  输入参数：无。
  返 回 值：无。
  说    明：非正式角色不因此被当作PASS；缺口属于内容交付项，待团队锁定范围。
 ***************************************************************************/
void ReportStarterReadiness() {
  for (const auto pool :
       {content::CardPool::Ironclad, content::CardPool::Silent,
        content::CardPool::Ronin}) {
    const auto deck = content::StarterDeck(pool);
    std::set<battle::CardDefinitionId> missing;
    for (const auto& entry : deck) {
      const auto* info = content::FindCardInfo(entry.definition);
      if (!info || !info->CanPlayForm(entry.upgraded))
        missing.insert(entry.definition);
    }
    std::cout << "[READINESS] pool=" << static_cast<int>(pool)
              << " starter=" << deck.size()
              << " missing definitions=" << missing.size();
    for (const auto id : missing) {
      const auto* info = content::FindCardInfo(id);
      if (info) std::cout << " / " << info->name;
    }
    std::cout << '\n';
  }
}

// 抽牌堆检索和自动出牌须留下真实库存；只从公开开场手牌找实例，不预设洗牌顺序。
/***************************************************************************
  函数名称：StartWithCard
  功    能：开始带有牌。
  输入参数：core：执行战斗规则的核心对象；actor：发起效果的实体编号；ally：队友；form：卡牌当前形态。
  返 回 值：当前发布状态的快照副本。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
battle::BattleSnapshot StartWithCard(battle::BattleSystem& core,
                                     const battle::PlayerSetup& actor,
                                     const battle::PlayerSetup& ally,
                                     const battle::CardForm& form) {
  const auto id = actor.permanentDeck.front().definition;
  for (std::uint64_t i = 1; i <= 64; ++i) {
    const auto started = core.start(
        {battle::BattleId{i}, kSeed + i - 1, {actor, ally}, {kEnemy}});
    Require(!started.error && !started.update.stopped && started.update.frame,
            "Released form cannot start via public API");
    const auto& snap = started.update.frame->snapshot;
    const auto player = FindPlayer(snap, kHost);
    Require(player.hand.size() ==
                    std::min<std::size_t>(5, actor.permanentDeck.size()) &&
                player.hand.size() + player.piles.draw ==
                    actor.permanentDeck.size() &&
                player.energy == kFormEnergy + form.energyOnDraw &&
                FindPlayer(snap, kGuest).energy == kFormEnergy,
            "Opening hand, draw stock or draw-triggered energy mismatch");
    if (form.innate) {
      Require(player.hand.front().definition == id && player.hand.size() == 5 &&
                  player.piles.draw > 0,
              "Innate card must be drawn first without an extra draw");
    }
    if (std::any_of(player.hand.begin(), player.hand.end(),
                    [id](const auto& c) { return c.definition == id; }))
      return snap;
    Require(core.abort(snap.stamp.battle, battle::BattleStopReason::RoomAborted)
                .stopped.has_value(),
            "Could not reset opening hand fixture");
  }
  throw std::runtime_error("No opening hand contained the tested card");
}

/***************************************************************************
  函数名称：CheckCachedReceipt
  功    能：验证已缓存回执的行为。
  输入参数：core：执行战斗规则的核心对象；command：待提交的战斗操作；expected：预期结果。
  返 回 值：无。
  说    明：处理过程中调用 EncodedSnapshot、core.snapshot、core.submit。
 ***************************************************************************/
void CheckCachedReceipt(battle::BattleSystem& core,
                        const battle::CommandEnvelope& command,
                        const battle::CommandResult& expected) {
  const auto before = EncodedSnapshot(core.snapshot());
  const auto retry = core.submit(command.claimedPlayer, command);
  Require(
      !retry.stopped && !retry.frame && retry.results.size() == 1 &&
          EncodedReceipt(retry.results.front()) == EncodedReceipt(expected) &&
          EncodedSnapshot(core.snapshot()) == before,
      "Retried command changed state or returned a stale receipt");
}

/***************************************************************************
  函数名称：CheckRejectedPlay
  功    能：验证被拒绝出牌的行为。
  输入参数：core：执行战斗规则的核心对象；command：待提交的战斗操作；error：错误信息的输出位置。
  返 回 值：无。
  说    明：处理过程中调用 EncodedSnapshot、core.snapshot、core.submit。
 ***************************************************************************/
void CheckRejectedPlay(
    battle::BattleSystem& core, const battle::CommandEnvelope& command,
    battle::CommandError error = battle::CommandError::InvalidChoice) {
  const auto before = EncodedSnapshot(core.snapshot());
  const auto update = core.submit(command.claimedPlayer, command);
  Require(!update.stopped && !update.frame && update.results.size() == 1 &&
              CountReceipt({update}, command.claimedPlayer, command.id,
                           battle::CommandState::Rejected) == 1 &&
              update.results.front().error == error &&
              EncodedSnapshot(core.snapshot()) == before,
          "Rejection returned the wrong error or mutated public state");
  CheckCachedReceipt(core, command, update.results.front());
}

/***************************************************************************
  函数名称：Status
  功    能：获取状态信息。
  输入参数：combatant：参战实体；type：状态类型编号。
  返 回 值：状态。
  说    明：供内容网络相关用例使用。
 ***************************************************************************/
int Status(const battle::CombatantView& combatant, battle::StatusTypeId type) {
  const auto it =
      std::find_if(combatant.statuses.begin(), combatant.statuses.end(),
                   [type](const auto& status) { return status.type == type; });
  return it == combatant.statuses.end() ? 0 : it->stacks;
}

/***************************************************************************
  函数名称：CheckPublishedForms
  功    能：用真实注册表和BattleSystem公共入口逐一回归B已发布的形态。
  输入参数：无。
  返 回 值：无。
  说    明：按形态补齐候选、库存和队友目标；核对实付、自动出牌、归宿与重发。禁打形态应收到拒绝回执，
            能力正常离场而不进入弃牌或消耗堆。
 ***************************************************************************/
void CheckPublishedForms() {
  IntegrationRegistry registry(500, kFormEnergy);
  std::size_t tested = 0;
  std::size_t failed = 0;
  std::size_t definitions = 0, published = 0, rejectedForms = 0;
  for (const auto& info : content::CardCatalog()) {
    if (const auto* registered = content::BattleContent().findCard(info.id)) {
      ++definitions;
      published += 1 + registered->upgraded.has_value();
    }
    for (const bool upgraded : {false, true}) {
      try {
        const auto* definition = registry.findCard(info.id);
        const auto* official = content::BattleContent().findCard(info.id);
        const bool publishedForm = info.CanPlayForm(upgraded);
        Require(publishedForm == bool(definition &&
                                      (!upgraded || definition->upgraded)) &&
                    publishedForm ==
                        bool(official && (!upgraded || official->upgraded)),
                "Catalog and battle registries disagree about this form");
        battle::BattleSystem core(registry);
        auto actor = MakePlayer(kHost, {{info.id, upgraded}});
        auto ally = MakePlayer(kGuest, {{kDefend, false}});
        if (!publishedForm) {
          const auto rejected =
              core.start({battle::BattleId{1}, kSeed, {actor, ally}, {kEnemy}});
          Require(upgraded && definition && !definition->upgraded &&
                      rejected.error == battle::SetupError::InvalidContent &&
                      !rejected.update.frame && !rejected.update.stopped,
                  "Invalid upgrade unexpectedly started via the public API");
          ++rejectedForms;
          continue;
        }
        const auto& form = upgraded ? *definition->upgraded : definition->base;
        actor.hp = actor.maxHp = 100;
        const auto design = upgraded ? info.upgradedCost : info.baseCost;
        Require(design && form.unplayable == (design == content::kUnplayable) &&
                    form.xCost == (design == content::kXCost) &&
                    form.energyCost == std::max(0, *design),
                "Design cost and registered payment mode differ");
        /***************************************************************************
          类型名称：ChoiceExpectation
          功    能：保存选择预期相关的规则、定义、采样。
          说    明：包含 rule、definitions、sample 字段。
         ***************************************************************************/
        struct ChoiceExpectation {
          battle::TargetRule rule;
          std::optional<std::vector<battle::CardDefinitionId>> definitions;
          std::size_t sample = 0;
        };
        std::vector<ChoiceExpectation> choices;
        std::size_t autoCount = info.id == kTrap ? 2 : 0;
        bool autoExhaust = info.id == kTrap;
        bool randomExhaust = false;
        if (info.id == kMidnight)
          ally.permanentDeck.push_back({kExhaustSkill, false});
        std::optional<battle::CardChange> costChange;
        int gain = info.id == content::CardId(content::CardPool::Colorless, 46)
                       ? (upgraded ? 3 : 2)
                       : 0;
        if (info.id == content::CardId(content::CardPool::Ronin, 113))
          gain = 1;  // 见切置顶防御。
        const auto add = [&](battle::CardDefinitionId id, std::size_t n = 1) {
          actor.permanentDeck.insert(actor.permanentDeck.end(), n,
                                     battle::DeckEntry{id, false});
        };
        const bool roundReduction =
            form.reduction == battle::CostReduction::AttacksThisRound ||
            form.reduction == battle::CostReduction::SkillsThisRound;
        const bool teamReduction =
            form.reduction == battle::CostReduction::TeamExhausted;
        Require(
            teamReduction == (info.id == kMidnight) &&
                (!teamReduction || *design == 12),
            "Midnight must quote 12 minus the team's actual exhaust history");
        if (form.innate) add(kDefend, 9);
        if (roundReduction) {
          add(kStrike);
          add(kDefend);
        }
        if (teamReduction) {
          add(kDefend);
          add(kExhaustSkill);
        }
        if (info.id == kTrap) {
          add(kExhaustSkill);
          add(kShiv, 2);
        }
        if (info.id == kGaze || info.id == kRandomAim || info.id == kEntropy)
          add(kDefend, 10);
        if (info.id == kFeintPower) add(kStrike, 10);
        for (const auto& effect : form.effects) {
          const auto* primitive =
              std::get_if<battle::PrimitiveEffectSpec>(&effect);
          if (!primitive) continue;
          if (const auto* energy =
                  std::get_if<battle::GainEnergySpec>(&primitive->effect)) {
            Require(primitive->targets == battle::TargetBinding::Actor,
                    "Unexpected energy recipient");
            gain += energy->amount;
          } else if (const auto* choice =
                         std::get_if<battle::RequestChoiceSpec>(
                             &primitive->effect)) {
            choices.push_back({choice->rule, choice->allowedDefinitions});
            if (choice->rule.domain == battle::TargetDomain::OwnDraw) {
              // 首轮除被测牌外最多抽四张，故两类牌在堆内均有剩余。
              add(kDefend, 5);
              add(kStrike, 5);
            } else {
              add(kDefend);
              if (info.id == kPlan ||
                  info.id == content::CardId(content::CardPool::Silent, 220))
                add(kStrike);
            }
          } else if (const auto* operation =
                         std::get_if<battle::ColorlessOperationSpec>(
                             &primitive->effect);
                     operation && operation->operation ==
                                      battle::ColorlessOperation::Discover) {
            Require(info.id == kDiscovery,
                    "New generated choice needs explicit integration coverage");
            choices.push_back(
                {{battle::TargetDomain::GeneratedCards, 1, 1}, std::nullopt});
            add(kStrike);
          } else if (const auto* pile = std::get_if<battle::PileOperationSpec>(
                         &primitive->effect);
                     pile &&
                     pile->operation == battle::PileOperation::SampleDraw) {
            Require(info.id == kSample && pile->amount == 3,
                    "Seek must offer up to three actual draw instances");
            choices.push_back(
                {{battle::TargetDomain::OwnDraw, 1, 1}, std::nullopt, 3});
            add(kDefend, 5);
            add(kStrike, 5);
          } else if (const auto* automatic = std::get_if<battle::AutoPlaySpec>(
                         &primitive->effect)) {
            autoCount = automatic->count + (automatic->useX ? kFormEnergy : 0);
            autoExhaust = automatic->exhaust;
            add(kStrike, 4 + autoCount);
          } else if (const auto* selection =
                         std::get_if<battle::AutomaticCardSelectionSpec>(
                             &primitive->effect)) {
            randomExhaust =
                selection->mode == battle::CardSelectionMode::RandomOne &&
                selection->destination == battle::CardZone::Exhaust;
            add(kStrike);
            add(kDefend);
          } else if (const auto* change = std::get_if<battle::ModifyCardsSpec>(
                         &primitive->effect)) {
            if (change->change == battle::CardChange::CostCap ||
                change->change == battle::CardChange::CostFree) {
              costChange = change->change;
              add(kBash);
              add(kStrike);
              add(content::CardId(content::CardPool::Colorless, 54));
              add(content::CardId(content::CardPool::Special, 5));
            } else if (change->set == battle::CardSet::RandomDrawNoReplay) {
              add(kStrike, 8);
            }
          }
        }
        if (form.playCondition == battle::PlayCondition::OwnDrawEmpty) {
          battle::BattleSystem blocked(registry);
          auto extra = actor;
          extra.permanentDeck.assign(6, battle::DeckEntry{info.id, upgraded});
          const auto before = StartWithCard(blocked, extra, ally, form);
          Require(FindPlayer(before, kHost).piles.draw == 1,
                  "Non-empty draw fixture failed");
          CheckRejectedPlay(blocked,
                            {before.stamp, kHost, battle::CommandId{1}, 1,
                             battle::PlayCardCommand{
                                 FindCard(before, kHost, info.id).id, {}}});
        }
        auto snap = StartWithCard(core, actor, ally, form);
        battle::ClientSequence sequence = 1, guestSequence = 1;
        const auto prepare = [&](battle::CardDefinitionId id,
                                 battle::PlayerId owner = kHost) {
          auto& nextSequence = owner == kHost ? sequence : guestSequence;
          const battle::CommandId command{nextSequence};
          const auto old = FindPlayer(snap, owner);
          const auto instance = FindCard(snap, owner, id);
          const bool exhaust = id == kShiv || id == kExhaustSkill;
          std::vector<battle::EntityId> target;
          if (id == kStrike || id == kShiv)
            target.push_back(snap.enemies.front().combatant.id);
          const auto prep = core.submit(
              owner, {snap.stamp, owner, command, nextSequence++,
                      battle::PlayCardCommand{instance.id, target}});
          Require(!prep.stopped && prep.frame &&
                      CountReceipt({prep}, owner, command) == 1,
                  "Failed to prepare an actual discard/exhaust/history");
          snap = core.snapshot();
          const auto player = FindPlayer(snap, owner);
          Require(player.energy == old.energy - instance.energyCost &&
                      player.piles.discard == old.piles.discard + !exhaust &&
                      player.piles.exhaust == old.piles.exhaust + exhaust,
                  "Preparation cost or pile mismatch");
          return instance;
        };
        int quote =
            form.xCost ? FindPlayer(snap, kHost).energy : form.energyCost;
        if (!choices.empty() &&
            choices.front().rule.domain == battle::TargetDomain::OwnDiscard)
          prepare(kDefend);
        if (roundReduction) {
          const bool attacks =
              form.reduction == battle::CostReduction::AttacksThisRound;
          prepare(attacks ? kDefend : kStrike);
          Require(FindCard(snap, kHost, info.id).energyCost == quote,
                  "Wrong card class reduced the cost");
          prepare(attacks ? kStrike : kDefend);
          quote = std::max(0, quote - 1);
        }
        if (teamReduction) {
          prepare(kDefend);
          Require(FindCard(snap, kHost, info.id).energyCost == 12,
                  "Normal discard reduced Midnight's cost");
          prepare(kExhaustSkill, kGuest);
          Require(FindCard(snap, kHost, info.id).energyCost == 11,
                  "Ally exhaust did not reduce Midnight's cost");
          prepare(kExhaustSkill);
          quote = 10;
        }
        std::vector<battle::CardInstanceId> exhaustedShivs;
        if (info.id == kTrap) {
          prepare(
              kExhaustSkill);  // 留一张非小刀在同一消耗堆，验证不会被自动打出。
          exhaustedShivs.push_back(prepare(kShiv).id);
          exhaustedShivs.push_back(prepare(kShiv).id);
        }
        const auto card = FindCard(snap, kHost, info.id);
        Require(card.upgraded == upgraded && card.energyCost >= 0 &&
                    card.energyCost == quote,
                "Public hand form/cost mismatch");
        std::vector<battle::EntityId> targets;
        if (form.playTargets.domain == battle::TargetDomain::LivingEnemies &&
            form.playTargets.minCount == 1 && form.playTargets.maxCount == 1) {
          targets.push_back(snap.enemies.at(0).combatant.id);
        } else if (form.playTargets.domain ==
                       battle::TargetDomain::OtherLivingPlayers &&
                   form.playTargets.minCount == 1 &&
                   form.playTargets.maxCount == 1) {
          targets.push_back(FindPlayer(snap, kGuest).combatant.id);
        } else {
          Require(form.playTargets.domain == battle::TargetDomain::None &&
                      form.playTargets.minCount == 0 &&
                      form.playTargets.maxCount == 0,
                  "New play target domain needs explicit integration coverage");
        }
        if (!form.unplayable) {
          const battle::CommandId bad{sequence};
          const bool enemyTarget =
              form.playTargets.domain == battle::TargetDomain::LivingEnemies;
          CheckRejectedPlay(
              core,
              {snap.stamp, kHost, bad, sequence++,
               battle::PlayCardCommand{
                   card.id,
                   {enemyTarget ? FindPlayer(snap, kGuest).combatant.id
                                : snap.enemies.front().combatant.id}}},
              battle::CommandError::InvalidTarget);
        }
        const battle::CommandId play{sequence};
        const battle::CommandEnvelope command{
            snap.stamp, kHost, play, sequence++,
            battle::PlayCardCommand{card.id, std::move(targets)}};
        if (form.unplayable) {
          CheckRejectedPlay(core, command);
          ++tested;
          continue;
        }
        std::vector<battle::BattleUpdate> updates{core.submit(kHost, command)};
        std::optional<battle::ChoiceRequestId> previousRequest;
        for (const auto& expectedChoice : choices) {
          const auto& rule = expectedChoice.rule;
          const auto waiting = core.snapshot();
          const auto& choice = waiting.pendingChoice;
          const auto& step = updates.back();
          Require(
              !step.stopped && step.frame && choice &&
                  choice->request != previousRequest &&
                  CountReceipt({step}, kHost, play,
                               battle::CommandState::WaitingForInput) == 1 &&
                  CountEvents<battle::ChoiceRequestedEvent>({step}) == 1 &&
                  FindPlayer(waiting, kHost).energy ==
                      FindPlayer(snap, kHost).energy - card.energyCost &&
                  choice->owner == kHost &&
                  choice->rule.domain == rule.domain &&
                  choice->rule.minCount == rule.minCount &&
                  choice->rule.maxCount == rule.maxCount &&
                  !choice->cardOptions.empty() &&
                  choice->options.size() == choice->cardOptions.size(),
              "Missing candidate, fresh request, waiting receipt, or single payment");
          previousRequest = choice->request;
          CheckCachedReceipt(core, command, step.results.back());
          const auto source = battle::ChoiceSourceZone(rule.domain);
          const bool generated =
              rule.domain == battle::TargetDomain::GeneratedCards;
          Require(source || generated, "Unknown choice source");
          const auto candidates = source ? core.pileCards(kHost, *source)
                                         : std::vector<battle::CardView>{};
          const auto allowed = [&](const battle::CardView& value) {
            if (info.id == content::CardId(content::CardPool::Colorless, 14) ||
                info.id == content::CardId(content::CardPool::Colorless, 15)) {
              return value.definition ==
                     (info.id ==
                              content::CardId(content::CardPool::Colorless, 14)
                          ? kDefend
                          : kStrike);
            }
            if (info.id == content::CardId(content::CardPool::Silent, 220))
              return value.definition == kDefend;
            return !expectedChoice.definitions ||
                   std::find(expectedChoice.definitions->begin(),
                             expectedChoice.definitions->end(),
                             value.definition) !=
                       expectedChoice.definitions->end();
          };
          std::set<battle::CardInstanceId> remaining;
          for (const auto& candidate : candidates)
            if (allowed(candidate)) remaining.insert(candidate.id);
          const auto expectedCount =
              expectedChoice.sample
                  ? std::min(remaining.size(), expectedChoice.sample)
                  : remaining.size();
          Require(choice->cardOptions.size() == (generated ? 3 : expectedCount),
                  "Wrong candidate count, filter or sample size");
          std::set<battle::CardDefinitionId> generatedDefinitions;
          std::set<battle::CardInstanceId> generatedIds;
          const auto waitingPlayer = FindPlayer(waiting, kHost);
          for (std::size_t i = 0; i < choice->cardOptions.size(); ++i) {
            const auto& candidate = choice->cardOptions[i];
            Require(candidate.id ==
                        std::get<battle::CardInstanceId>(choice->options[i]),
                    "Choice option ID and card view differ");
            if (generated) {
              const auto* info = content::FindCardInfo(candidate.definition);
              Require(
                  info && info->pool == content::CardPool::Ironclad &&
                      info->IsCharacterReward(true) &&
                      info->CanPlayForm(false) && !candidate.upgraded &&
                      candidate.energyCost == 0 &&
                      generatedDefinitions.insert(candidate.definition)
                          .second &&
                      generatedIds.insert(candidate.id).second &&
                      candidate.id != card.id &&
                      std::none_of(waitingPlayer.hand.begin(),
                                   waitingPlayer.hand.end(),
                                   [&](const auto& value) {
                                     return value.id == candidate.id;
                                   }),
                  "Discovery must offer distinct virtual options from the owner's reward pool");
            } else {
              const auto actual = std::find_if(
                  candidates.begin(), candidates.end(),
                  [&](const auto& value) { return value.id == candidate.id; });
              Require(
                  actual != candidates.end() &&
                      candidate.definition == actual->definition &&
                      candidate.energyCost == actual->energyCost &&
                      candidate.upgraded == actual->upgraded &&
                      remaining.erase(candidate.id) == 1,
                  "Bad or duplicate candidate identity, zone, filter or cost");
            }
          }
          const auto selected = choice->cardOptions.front().id;
          const battle::CommandId wrongOwner{guestSequence};
          CheckRejectedPlay(
              core, {waiting.stamp, kGuest, wrongOwner, guestSequence++,
                     battle::ChooseCardsCommand{choice->request, {selected}}});
          const auto omitted = std::find_if(
              candidates.begin(), candidates.end(), [&](const auto& value) {
                return remaining.count(value.id) || !allowed(value);
              });
          const battle::CommandId invalid{sequence};
          CheckRejectedPlay(
              core,
              {waiting.stamp, kHost, invalid, sequence++,
               battle::ChooseCardsCommand{
                   choice->request,
                   {omitted != candidates.end() ? omitted->id : card.id}}});
          const battle::CommandId reply{sequence};
          const battle::CommandEnvelope answer{
              waiting.stamp, kHost, reply, sequence++,
              battle::ChooseCardsCommand{choice->request, {selected}}};
          updates.push_back(core.submit(kHost, answer));
          Require(!updates.back().stopped && updates.back().frame &&
                      CountReceipt({updates.back()}, kHost, reply) == 1,
                  "Valid choice not accepted");
          CheckCachedReceipt(core, answer, updates.back().results.front());
          if (generated) {
            const auto resumed = FindPlayer(core.snapshot(), kHost);
            Require(resumed.hand.size() == waitingPlayer.hand.size() + 1,
                    "Discovery must add exactly one real card to hand");
            const auto& created = resumed.hand.back();
            Require(
                created.id != selected &&
                    created.definition ==
                        choice->cardOptions.front().definition &&
                    !created.upgraded && created.energyCost == 0 &&
                    resumed.piles.draw == waitingPlayer.piles.draw &&
                    CountEvents<battle::CardDrawnEvent>(updates) == 0,
                "Discovery must create only the selected definition as a new free instance, not draw it");
          } else if (expectedChoice.sample) {
            const auto resumed = FindPlayer(core.snapshot(), kHost);
            Require(
                resumed.hand.size() ==
                        FindPlayer(waiting, kHost).hand.size() + 1 &&
                    resumed.hand.back().id == selected &&
                    resumed.piles.draw + 1 == candidates.size() &&
                    CountEvents<battle::CardDrawnEvent>(updates) == 0,
                "Seek did not move the selected instance alone, or incorrectly counted it as a draw");
          }
        }
        const auto& update = updates.back();
        Require(!update.stopped && update.frame &&
                    CountReceipt({update}, kHost, play) == 1,
                "Released form did not finish public command");
        const auto after = core.snapshot();
        const auto player = FindPlayer(after, kHost);
        if (info.id == kPrepare || info.id == kSurvivor) {
          const bool top = info.id == kPrepare;
          Require(form.energyCost == 1 && choices.size() == 1 &&
                      player.combatant.block ==
                          (top ? 7 : 8) + (upgraded ? 3 : 0) &&
                      player.piles.draw == (top ? 1u : 0u) &&
                      player.piles.discard == (top ? 1u : 2u),
                  "Starter choice cost, block or destination mismatch");
        }
        Require(after.stamp.version == snap.stamp.version + updates.size() &&
                    !after.pendingChoice &&
                    after.phase == battle::BattlePhase::PlayerAction &&
                    !after.outcome &&
                    player.energy == FindPlayer(snap, kHost).energy -
                                         card.energyCost + gain &&
                    FindPlayer(after, kGuest).energy ==
                        FindPlayer(snap, kGuest).energy &&
                    CountEvents<battle::EnergyGainedEvent>(updates) ==
                        (gain ? 1u : 0u) &&
                    CountEvents<battle::ChoiceRequestedEvent>(updates) ==
                        choices.size() &&
                    CountEvents<battle::CardPlayedEvent>(updates) ==
                        1 + autoCount &&
                    std::none_of(
                        player.hand.begin(), player.hand.end(),
                        [&](const auto& value) { return value.id == card.id; }),
                "Public post-play state or event mismatch");
        const bool power = info.kind == content::CardKind::Power;
        const auto destination = form.exhaustOnPlay ? battle::CardZone::Exhaust
                                                    : battle::CardZone::Discard;
        std::set<battle::CardInstanceId> played;
        std::vector<battle::CardInstanceId> children;
        unsigned moves = 0;
        for (const auto& step : updates) {
          for (const auto& event : step.frame->events) {
            if (const auto* use =
                    std::get_if<battle::CardPlayedEvent>(&event.data)) {
              const bool parent = use->card.id == card.id;
              Require(
                  use->player == kHost && played.insert(use->card.id).second &&
                      use->card.definition == (parent             ? info.id
                                               : info.id == kTrap ? kShiv
                                                                  : kStrike) &&
                      use->card.upgraded ==
                          ((parent || info.id == kTrap) && upgraded) &&
                      use->card.energyCost == (parent ? card.energyCost : 0),
                  "Bad real-play identity or payment event");
              if (!parent) children.push_back(use->card.id);
            } else if (const auto* move =
                           std::get_if<battle::CardMovedEvent>(&event.data)) {
              if (move->card.id != card.id) continue;
              Require(move->player == kHost &&
                          move->from == battle::CardZone::Resolving &&
                          move->to == destination && &step == &updates.back(),
                      "Wrong final card move");
              ++moves;
            } else if (const auto* energy =
                           std::get_if<battle::EnergyGainedEvent>(
                               &event.data)) {
              Require(energy->player == kHost && energy->amount == gain,
                      "Unexpected energy gain event");
            }
          }
        }
        Require(played.erase(card.id) == 1 && moves == (power ? 0u : 1u),
                "Missing parent play or incorrect power/discard/exhaust event");
        for (auto zone : {battle::CardZone::Draw, battle::CardZone::Discard,
                          battle::CardZone::Exhaust}) {
          const auto pile = core.pileCards(kHost, zone);
          Require(std::count_if(pile.begin(), pile.end(),
                                [&](const auto& c) {
                                  return c.id == card.id;
                                }) == (!power && zone == destination),
                  "Wrong parent card destination");
          if (zone == (autoExhaust ? battle::CardZone::Exhaust
                                   : battle::CardZone::Discard)) {
            for (const auto& child : pile) played.erase(child.id);
          }
        }
        Require(played.empty(),
                "Auto-played card missing from its destination");
        if (info.id == kTrap) {
          const auto exhaust = core.pileCards(kHost, battle::CardZone::Exhaust);
          Require(
              children == exhaustedShivs && exhaust.size() == 3 &&
                  after.enemies.front().combatant.hp ==
                      snap.enemies.front().combatant.hp -
                          2 * (upgraded ? 6 : 4) &&
                  CountEvents<battle::CardDrawnEvent>(updates) == 0,
              "Blade Trap must auto-play only the two initial exhausted Shivs once on its target");
        } else if (autoCount) {
          Require(
              player.piles.draw == 0 &&
                  CountEvents<battle::CardDrawnEvent>(updates) == 0 &&
                  after.enemies.front().combatant.hp ==
                      500 - 6 * static_cast<int>(autoCount),
              "Automatic strikes should resolve for free, not count as draws");
        }
        if (teamReduction) {
          Require(
              after.enemies.front().combatant.hp == 500 - (upgraded ? 72 : 60),
              "Midnight's damage should not depend on its discounted payment");
        }
        if (randomExhaust) {
          const auto pile = core.pileCards(kHost, battle::CardZone::Exhaust);
          Require(
              player.hand.size() == 1 && pile.size() == 1 &&
                  pile.front().id != player.hand.front().id &&
                  ((pile.front().definition == kStrike &&
                    player.hand.front().definition == kDefend) ||
                   (pile.front().definition == kDefend &&
                    player.hand.front().definition == kStrike)),
              "Random exhaust must remove exactly one eligible card without requesting input");
        }
        if (costChange) {
          const auto bash = FindCard(after, kHost, kBash).energyCost;
          const auto strike = FindCard(after, kHost, kStrike).energyCost;
          Require(FindCard(after, kHost,
                           content::CardId(content::CardPool::Colorless, 54))
                              .energyCost == player.energy &&
                      FindCard(after, kHost,
                               content::CardId(content::CardPool::Special, 5))
                              .energyCost == 0,
                  "A fixed-cost modifier leaked into X or unplayable quotes");
          if (*costChange == battle::CardChange::CostCap) {
            Require(bash == 1 && strike == 1,
                    "Cost cap should only lower a cost above one");
          } else if (info.id ==
                     content::CardId(content::CardPool::Colorless, 25)) {
            Require(
                (bash == 0 && strike == 1) || (bash == 2 && strike == 0),
                "Madness should make exactly one positive fixed-cost card free");
          } else {
            Require(bash == 0 && strike == 0,
                    "Not all eligible cards became free");
          }
        }
        CheckCachedReceipt(core, command, update.results.back());
        if (info.id == kFan) {
          Require(
              Status(player.combatant, battle::kFanStatus) == 1 &&
                  !Status(FindPlayer(after, kGuest).combatant,
                          battle::kFanStatus) &&
                  player.hand.size() == (upgraded ? 5u : 4u) &&
                  std::all_of(player.hand.begin(), player.hand.end(),
                              [](const auto& knife) {
                                return knife.definition == kShiv &&
                                       !knife.upgraded && knife.energyCost == 0;
                              }),
              "Fan of Knives must generate only ordinary Shivs for its owner");
          const battle::CommandId child{sequence};
          const auto hit = core.submit(
              kHost, {after.stamp, kHost, child, sequence++,
                      battle::PlayCardCommand{player.hand.front().id, {}}});
          Require(
              hit.frame && !hit.stopped &&
                  CountReceipt({hit}, kHost, child) == 1 &&
                  CountEvents<battle::DamageAppliedEvent>({hit}) == 1 &&
                  hit.frame->snapshot.enemies.front().combatant.hp == 496 &&
                  FindPlayer(hit.frame->snapshot, kHost).piles.exhaust == 1,
              "Fan of Knives must make the selected Shiv playable without a target");
        }
        if (info.id == kGaze || info.id == kRandomAim) {
          const bool gaze = info.id == kGaze;
          const auto status =
              gaze ? battle::kPetrifyStatus : battle::kRandomAimStatus;
          Require(
              Status(player.combatant, status) == 1 &&
                  !Status(FindPlayer(after, kGuest).combatant, status) &&
                  (!gaze ||
                   (player.hand.size() == 7 &&
                    CountEvents<battle::CardDrawnEvent>(updates) == 3 &&
                    player.piles.exhaust == 1)),
              "Gaze or Random Aim applied to the wrong seat or missed its effect");
          const battle::CommandId end{sequence}, allyEnd{guestSequence};
          const auto ready = core.submit(
              kHost,
              {after.stamp, kHost, end, sequence++, battle::EndTurnCommand{}});
          Require(ready.frame && !ready.stopped &&
                      CountReceipt({ready}, kHost, end) == 1 &&
                      ready.frame->snapshot.stamp.round == 1,
                  "First Ready must not start the next round");
          const auto next =
              core.submit(kGuest, {ready.frame->snapshot.stamp, kGuest, allyEnd,
                                   guestSequence++, battle::EndTurnCommand{}});
          Require(next.frame && !next.stopped &&
                      CountReceipt({next}, kGuest, allyEnd) == 1,
                  "Round with active Gaze or Random Aim must advance");
          const auto& round = next.frame->snapshot;
          const auto newPlayer = FindPlayer(round, kHost);
          const auto teammate = FindPlayer(round, kGuest);
          Require(
              round.stamp.round == 2 &&
                  newPlayer.hand.size() == (gaze ? 4u : 5u) &&
                  teammate.hand.size() == 1 &&
                  newPlayer.energy == kFormEnergy + !gaze &&
                  teammate.energy == kFormEnergy &&
                  Status(newPlayer.combatant, status) == 1,
              "Gaze and Random Aim must affect only their owner's next turn");
        }
        if (info.id == kEntropy || info.id == kFeintPower) {
          const bool entropy = info.id == kEntropy;
          const battle::CommandId end{sequence}, allyEnd{guestSequence};
          const auto ready = core.submit(
              kHost,
              {after.stamp, kHost, end, sequence++, battle::EndTurnCommand{}});
          Require(ready.frame && !ready.stopped &&
                      CountReceipt({ready}, kHost, end) == 1 &&
                      ready.frame->snapshot.stamp.round == 1,
                  "First Ready must not start the next round");
          const battle::CommandEnvelope advance{
              ready.frame->snapshot.stamp, kGuest, allyEnd, guestSequence++,
              battle::EndTurnCommand{}};
          const auto paused = core.submit(kGuest, advance);
          Require(
              paused.frame && !paused.stopped &&
                  CountReceipt({paused}, kGuest, allyEnd,
                               battle::CommandState::WaitingForInput) == 1 &&
                  CountEvents<battle::ChoiceRequestedEvent>({paused}) == 1,
              "Round-opening draw must pause the guest's Ready command");
          CheckCachedReceipt(core, advance, paused.results.front());
          const auto& opening = paused.frame->snapshot;
          const auto& choice = opening.pendingChoice;
          const auto actorAtDraw = FindPlayer(opening, kHost);
          const auto allyAtDraw = FindPlayer(opening, kGuest);
          const auto stock = entropy ? kDefend : kStrike;
          Require(
              opening.stamp.round == 2 &&
                  opening.phase == battle::BattlePhase::NextRound && choice &&
                  choice->owner == kHost &&
                  choice->rule.domain == battle::TargetDomain::OwnHand &&
                  choice->rule.minCount == 1 && choice->rule.maxCount == 1 &&
                  actorAtDraw.hand.size() == 5 &&
                  choice->cardOptions.size() == actorAtDraw.hand.size() &&
                  std::equal(choice->cardOptions.begin(),
                             choice->cardOptions.end(),
                             actorAtDraw.hand.begin(),
                             [stock](const auto& option, const auto& value) {
                               return option.id == value.id &&
                                      option.definition == stock &&
                                      option.definition == value.definition;
                             }),
              "After-draw choice must expose only the owner's five eligible draws");
          const auto selected = choice->cardOptions.front().id;
          const battle::CommandId wrong{guestSequence}, reply{sequence};
          CheckRejectedPlay(
              core, {opening.stamp, kGuest, wrong, guestSequence++,
                     battle::ChooseCardsCommand{choice->request, {selected}}});
          const auto resumed = core.submit(
              kHost, {opening.stamp, kHost, reply, sequence++,
                      battle::ChooseCardsCommand{choice->request, {selected}}});
          Require(
              resumed.frame && !resumed.stopped &&
                  CountReceipt({resumed}, kHost, reply) == 1 &&
                  CountReceipt({resumed}, kGuest, allyEnd) == 1,
              "After-draw choice must settle both the reply and the original Ready command");
          const auto& round = resumed.frame->snapshot;
          const auto playerAfter = FindPlayer(round, kHost);
          const auto teammate = FindPlayer(round, kGuest);
          const auto replacement = std::find_if(
              playerAfter.hand.begin(), playerAfter.hand.end(),
              [selected](const auto& value) { return value.id == selected; });
          const auto* replacementInfo =
              replacement == playerAfter.hand.end()
                  ? nullptr
                  : content::FindCardInfo(replacement->definition);
          Require(
              round.stamp.round == 2 &&
                  round.phase == battle::BattlePhase::PlayerAction &&
                  !round.pendingChoice && playerAfter.hand.size() == 5 &&
                  replacementInfo && replacement->definition != stock &&
                  (entropy
                       ? replacementInfo->pool == content::CardPool::Ironclad &&
                             replacementInfo->IsCharacterReward(true) &&
                             !replacement->upgraded
                       : replacement->definition ==
                                 content::CardId(content::CardPool::Ronin,
                                                 601) &&
                             replacement->upgraded == upgraded) &&
                  std::count_if(playerAfter.hand.begin(),
                                playerAfter.hand.end(),
                                [stock](const auto& value) {
                                  return value.definition == stock;
                                }) == 4 &&
                  teammate.hand.size() == 1 &&
                  teammate.hand.front().definition == kDefend &&
                  (allyAtDraw.hand.empty() ||
                   teammate.hand.front().id == allyAtDraw.hand.front().id),
              "After-draw choice must transform exactly the selected owner instance and finish the round opening");
        }
        ++tested;
      } catch (const std::exception& e) {
        ++failed;
        std::cerr << "[FAIL] public form " << info.name << (upgraded ? "+" : "")
                  << ": " << e.what() << '\n';
      }
    }
  }
  std::cout << "[PUBLIC FORMS] " << tested << " passed / " << failed
            << " failed\n";
  Require(
      definitions == 317 && definitions == content::CardCatalog().size() &&
          tested == 622 && tested == published && rejectedForms == 12 &&
          tested + rejectedForms == definitions * 2 && failed == 0,
      "Public card form regression: released or rejected form coverage is incomplete");
  battle::BattleSystem core(registry);
  const auto unknown = content::CardId(content::CardPool::Colorless, 69);
  const auto rejected = core.start({battle::BattleId{1},
                                    kSeed,
                                    {MakePlayer(kHost, {{unknown, false}})},
                                    {kEnemy}});
  Require(rejected.error == battle::SetupError::InvalidContent &&
              !rejected.update.frame && !rejected.update.stopped,
          "Out-of-range definition unexpectedly started via the public API");
  std::cout << "[PASS] Released real B forms through public BattleSystem\n";
}

/***************************************************************************
  函数名称：CheckLocalAdventure
  功    能：以真实战士初始牌组完成单机胜利、奖励写回及下一场开战。
  输入参数：无。
  返 回 值：无。
  说    明：弱小测试敌人6HP使任一基础攻击都能胜利，不依赖洗牌具体顺序。
 ***************************************************************************/
void CheckLocalAdventure() {
  IntegrationRegistry registry(6);
  const auto deck = content::StarterDeck(content::CardPool::Ironclad);
  Require(deck.size() == 10,
          "Ironclad starter deck changed; review expected baseline");
  battle::GameState adventure(registry, {MakePlayer(kHost, deck)});
  battle::LocalBattleClient client(registry, kHost);
  const auto setup =
      adventure.beginBattle(battle::BattleId{1}, kSeed, {kEnemy});
  Require(setup.has_value(), "Local adventure entry rejected");
  const auto started = client.start(*setup);
  Require(!started.error && !started.update.stopped &&
              started.update.frame.has_value(),
          "Local battle start failed");
  auto snap = client.latestSnapshot();
  Require(snap.has_value(), "Initial local snapshot missing");
  const auto player = FindPlayer(*snap, kHost);
  const auto initial_updates = client.pollUpdates();
  Require(snap->stamp.round == 1 && player.energy == 3 &&
              player.hand.size() == 5 && player.piles.draw == 5 &&
              CountEvents<battle::CardDrawnEvent>(initial_updates) == 5,
          "Real starter deck did not enter first round correctly");
  Require(client.pollUpdates().empty(), "Initial queue consumed twice");
  const auto attack = std::find_if(
      player.hand.begin(), player.hand.end(), [](const auto& card) {
        return card.definition == kStrike || card.definition == kBash;
      });
  Require(attack != player.hand.end(),
          "Starter deck must contain a first-hand attack");
  const auto command = client.submit(
      snap->stamp,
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
  Require(
      adventure.chooseCardReward(battle::BattleId{1}, kHost, offers, 0) &&
          !adventure.chooseCardReward(battle::BattleId{1}, kHost, offers, 0),
      "Real upgraded B card reward was not idempotent");
  const auto next =
      adventure.beginBattle(battle::BattleId{2}, kSeed + 1, {kEnemy});
  Require(next && next->players.at(0).permanentDeck.size() == 11 &&
              next->players.at(0).permanentDeck.back().definition == kReward &&
              next->players.at(0).permanentDeck.back().upgraded,
          "Reward is missing from next entry");
  const auto next_start = client.start(*next);
  Require(!next_start.error && !next_start.update.stopped &&
              next_start.update.frame &&
              next_start.update.frame->snapshot.stamp.battle ==
                  battle::BattleId{2} &&
              next_start.update.frame->snapshot.stamp.version == 1,
          "Local next battle failed to restart cleanly");
  std::cout
      << "[PASS] Local: real starter deck -> victory -> reward -> next battle\n";
}

/***************************************************************************
  类型名称：OnlinePair
  功    能：在同一线程驱动真正的房主与访客TCP会话，收集双端公开更新。
  说    明：仅一份真实Core；不直接调用内部动作或伪造任何快照。夹具与会话按声明逆序析构，
            保证策略、冒险恢复回调和内容库生命周期有效。
 ***************************************************************************/
class OnlinePair {
 public:
  /***************************************************************************
    函数名称：OnlinePair
    功    能：启动回环监听并建立真实房主与冒险状态。
    输入参数：registry：供查找定义和规则的内容注册表；players：同一内容库及两席位的可信入场记录。
    返 回 值：无。
    说    明：用系统分配端口避免端口占用；内容库由调用方保持存活。
   ***************************************************************************/
  OnlinePair(const battle::ContentRegistry& registry,
             std::vector<battle::PlayerSetup> players)
      : adventure_(registry, protocol::RunId{1}, std::move(players)) {
    std::string error;
    auto listener = network::TcpSocket::Listen("127.0.0.1", 0, 8, &error);
    Require(listener.IsValid(), "Loopback listener failed");
    host_ = std::make_unique<network::HostSession>(
        std::move(listener), kRoom, "Host",
        std::make_unique<network::BattleCoreAdapter>(registry));
    host_client_ = std::make_unique<network::HostBattleClient>(*host_);
    guest_ = std::make_unique<network::GuestBattleClient>(
        "127.0.0.1", host_->Port(), kRoom, "Guest");
    Require(guest_->Valid() && guest_->StartJoin(),
            "Guest connection/join failed");
  }

  /***************************************************************************
    函数名称：Start
    功    能：完成真实房间准备、开场与双端首帧验收。
    输入参数：enemy：本次遭遇使用的敌人定义。
    返 回 值：双方已同步的首帧快照。
    说    明：房间Ready与战斗Ready是两种状态。
   ***************************************************************************/
  battle::BattleSnapshot Start(battle::EnemyDefinitionId enemy) {
    return Start(std::vector{enemy});
  }

  /***************************************************************************
    函数名称：Start
    功    能：启动当前测试场景。
    输入参数：encounter：遭遇配置。
    返 回 值：当前发布状态的快照副本。
    说    明：处理过程中调用 Require、Pump、guest_->SendReady。
   ***************************************************************************/
  battle::BattleSnapshot Start(
      const std::vector<battle::EnemyDefinitionId>& encounter) {
    Require(protocol::kProtocolVersion == 26,
            "Review integration coverage for new wire version");
    Pump([&] { return host_->GuestJoined() && guest_->JoinAccepted(); });
    Require(guest_->SendReady(true) && host_client_->SetLocalReady(true),
            "Lobby ready failed");
    Pump([&] {
      const auto room = host_->CurrentRoom();
      return room.players.size() == 2 && room.players[0].ready &&
             room.players[1].ready;
    });
    std::vector<protocol::EnemyDefinitionId> wireEncounter;
    for (const auto definition : encounter)
      wireEncounter.push_back(network::ToProtocol(definition));
    protocol::BattleSetup expected{protocol::BattleId{100}, kSeed,
                                   adventure_.Players(),
                                   std::move(wireEncounter)};
    Require(adventure_.StartRoomBattle(*host_, expected.battle,
                                       protocol::AdventureRoomId{1},
                                       expected.seed, expected.encounter),
            "Online start failed");
    Pump([&] { return SyncedAfter(0); });
    CheckFrames(host_updates_, guest_updates_, last_);
    const auto snap = Snapshot();
    Require(snap.stamp.version == 1 && snap.stamp.round == 1 &&
                snap.players.size() == 2 &&
                snap.phase == battle::BattlePhase::PlayerAction &&
                !snap.pendingChoice && !snap.outcome && !snap.enemies.empty() &&
                snap.enemies.size() == encounter.size() &&
                snap.enemies.front().intent,
            "Online initial snapshot invalid");
    const auto& setup = guest_->Session()->CurrentSetup();
    expected.seed = 0;
    for (auto& player : expected.players) {
      if (player.player != network::ToProtocol(kGuest))
        player.permanentDeck.clear();
    }
    Require(
        setup &&
            protocol::EncodeMessage(protocol::StartBattleMessage{*setup}) ==
                protocol::EncodeMessage(protocol::StartBattleMessage{expected}),
        "Guest did not receive the seat-scoped battle setup");
    return snap;
  }

  /***************************************************************************
    函数名称：Snapshot
    功    能：获取测试中的状态快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：处理过程中调用 host_client_->latestSnapshot、guest_->latestSnapshot、Require。
   ***************************************************************************/
  battle::BattleSnapshot Snapshot() const {
    const auto a = host_client_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    Require(a && b &&
                EncodedSnapshot(PublicSnapshot(*a)) ==
                    EncodedSnapshot(PublicSnapshot(*b)),
            "Latest public TCP snapshots differ");
    if (b->pendingChoice && b->pendingChoice->owner == kGuest) return *b;
    return *a;
  }

  /***************************************************************************
    函数名称：RequireOtherSeatCannotSeeCards
    功    能：要求其他席位无法查看卡牌。
    输入参数：owner：玩家身份；request：选择请求编号。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void RequireOtherSeatCannotSeeCards(battle::PlayerId owner,
                                      battle::ChoiceRequestId request) const {
    const auto& client =
        owner == kHost
            ? static_cast<const battle::IBattleClient&>(*guest_)
            : static_cast<const battle::IBattleClient&>(*host_client_);
    const auto snapshot = client.latestSnapshot();
    Require(snapshot && snapshot->pendingChoice &&
                snapshot->pendingChoice->owner == owner &&
                snapshot->pendingChoice->request == request &&
                snapshot->pendingChoice->options.empty() &&
                snapshot->pendingChoice->cardOptions.empty(),
            "Other seat saw private card choice candidates");
    const auto& frame =
        OnlyFrame(owner == kHost ? guest_updates_ : host_updates_);
    for (const auto& event : frame.events) {
      const auto* requested =
          std::get_if<battle::ChoiceRequestedEvent>(&event.data);
      if (!requested || requested->choice.request != request) continue;
      Require(requested->choice.options.empty() &&
                  requested->choice.cardOptions.empty(),
              "Choice event leaked private card candidates");
      return;
    }
    throw std::runtime_error("Other seat did not receive the waiting event");
  }

  // 从最近的真实 TCP 快照建立两个界面，不借助出牌事件或两端共享的状态。
  /***************************************************************************
    函数名称：RequirePlayerAbility
    功    能：要求玩家能力。
    输入参数：owner：玩家身份；ability：能力；amount：本次数值变化量；remaining：尚未处理的数量，
              默认为 std::nullopt。
    返 回 值：无。
    说    明：处理过程中调用 battle::PlayerAbilityId、host.GetState、guest.GetState。
   ***************************************************************************/
  void RequirePlayerAbility(
      battle::PlayerId owner, battle::PlayerAbility ability, int amount,
      std::optional<std::uint32_t> remaining = std::nullopt) const {
    const auto id = battle::PlayerAbilityId(ability);
    const auto check = [&](const auto& statuses, bool expected) {
      const auto it = std::find_if(
          statuses.begin(), statuses.end(), [&](const auto& status) {
            return status.ability_id == static_cast<std::uint32_t>(id);
          });
      Require(
          !expected
              ? it == statuses.end()
              : it != statuses.end() &&
                    it->type == cocosthespire::StatusType::kPlayerAbility &&
                    it->amount == amount && it->remaining_turns == remaining,
          "Wrong player ability, amount or lifetime in character status bar");
    };
    cocosthespire::BattleFacadeAdapter host(
        std::make_unique<cocosthespire::OnlineBattleView>(*host_client_),
        kHost);
    cocosthespire::BattleFacadeAdapter guest(
        std::make_unique<cocosthespire::OnlineBattleView>(*guest_), kGuest);
    const auto& a = host.GetState();
    const auto& b = guest.GetState();
    check(a.player.statuses, amount != 0 && owner == kHost);
    check(b.ally.statuses, amount != 0 && owner == kHost);
    check(b.player.statuses, amount != 0 && owner == kGuest);
    check(a.ally.statuses, amount != 0 && owner == kGuest);
  }

  /***************************************************************************
    函数名称：RequireEnemyNames
    功    能：要求敌人名称。
    输入参数：expected：预期结果。
    返 回 值：无。
    说    明：处理过程中调用 Snapshot、Require、hostView.EnemyName。
   ***************************************************************************/
  void RequireEnemyNames(const std::vector<std::string_view>& expected) const {
    const auto snap = Snapshot();
    Require(snap.enemies.size() == expected.size(),
            "Unexpected number of named enemy slots");
    const network::OnlineBattleClient* clients[] = {host_client_.get(),
                                                    guest_.get()};
    cocosthespire::OnlineBattleView hostView(*host_client_), guestView(*guest_);
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto entity = snap.enemies[i].combatant.id;
      Require(
          hostView.EnemyName(entity) == expected[i] &&
              guestView.EnemyName(entity) == expected[i],
          "Online enemy name differs from the official name for its encounter slot");
    }
    Require(hostView.EnemyName(battle::EntityId{}) == "敌人" &&
                guestView.EnemyName(battle::EntityId{}) == "敌人",
            "Unknown entities must use the generic name");
    for (const auto* client : clients) {
      Require(
          !client->EnemyDefinitionAt(battle::BattleId{}, 0) &&
              !client->EnemyDefinitionAt(snap.stamp.battle, expected.size()),
          "An old battle or missing slot must not resolve an enemy definition");
    }
  }

  /***************************************************************************
    函数名称：Receipt
    功    能：获取回执信息。
    输入参数：player：玩家身份；id：待定位的命令编号；copies：副本，默认为 1。
    返 回 值：命令的受理状态及错误信息。
    说    明：处理过程中调用 Require、EncodedReceipt。
   ***************************************************************************/
  battle::CommandResult Receipt(battle::PlayerId player, battle::CommandId id,
                                std::size_t copies = 1) const {
    const auto& own = player == kHost ? host_updates_ : guest_updates_;
    const auto& other = player == kHost ? guest_updates_ : host_updates_;
    for (const auto& update : other)
      Require(update.results.empty(), "Receipt leaked to other seat");
    std::optional<battle::CommandResult> receipt;
    for (const auto& update : own) {
      for (const auto& result : update.results) {
        Require(result.key.player == player &&
                    result.key.battle == battle::BattleId{100} && result.order,
                "Invalid receipt identity/order");
        if (result.key.id != id) continue;
        Require(copies > 0, "Unexpected duplicate receipt");
        --copies;
        Require(!receipt || EncodedReceipt(*receipt) == EncodedReceipt(result),
                "Resent receipt changed");
        receipt = result;
      }
    }
    Require(receipt && copies == 0, "Missing command receipt");
    return *receipt;
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：player：玩家身份；command：待提交的战斗操作；state：命令状态的当前状态；
              resend：是否重发，默认为 false；rejection：命令错误码参数。
    返 回 值：命令的受理状态及错误信息。
    说    明：处理过程中调用 Snapshot、port.submit、Require。
   ***************************************************************************/
  battle::CommandResult Submit(
      battle::PlayerId player, battle::BattleCommand command,
      battle::CommandState state, bool resend = false,
      battle::CommandError rejection = battle::CommandError::InvalidChoice) {
    const auto before = Snapshot();
    host_updates_.clear();
    guest_updates_.clear();
    battle::IBattleClient& port =
        player == kHost ? static_cast<battle::IBattleClient&>(*host_client_)
                        : static_cast<battle::IBattleClient&>(*guest_);
    const auto id = port.submit(before.stamp, std::move(command));
    Require(id != battle::CommandId{0},
            "Client did not accept local submission");
    if (resend) {
      Require(player == kGuest && guest_->Resend(network::ToProtocol(id)),
              "Guest resend failed");
    }
    const auto& own = player == kHost ? host_updates_ : guest_updates_;
    const auto copies = resend ? 2u : 1u;
    const bool rejected = state == battle::CommandState::Rejected;
    Pump([&] {
      return (rejected || SyncedAfter(before.stamp.version)) &&
             CountReceipt(own, player, id, state) >= copies;
    });
    const auto result = Receipt(player, id, copies);
    const auto after = Snapshot();
    Require(
        result.version == after.stamp.version && result.state == state &&
            result.error == (rejected ? rejection : battle::CommandError::None),
        "Wrong command result or version");
    if (rejected) {
      CheckUnchanged(before);
    } else {
      Require(after.stamp.version == before.stamp.version + 1,
              "Command advanced more than once");
      CheckFrames(host_updates_, guest_updates_, last_);
    }
    return result;
  }

  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：player：玩家身份；command：待提交的战斗操作。
    返 回 值：当前发布状态的快照副本。
    说    明：以 Snapshot() 为依据。
   ***************************************************************************/
  battle::BattleSnapshot Send(battle::PlayerId player,
                              battle::BattleCommand command) {
    Submit(player, std::move(command), battle::CommandState::Resolved);
    return Snapshot();
  }

  // 房主可重发已回执的命令；恢复后重发原出牌必须命中已刷新的最终回执。
  /***************************************************************************
    函数名称：ReplayHost
    功    能：回放房主。
    输入参数：expected：预期结果。
    返 回 值：无。
    说    明：处理过程中调用 Snapshot、Require、host_client_->Resend。
   ***************************************************************************/
  void ReplayHost(const battle::CommandResult& expected) {
    const auto before = Snapshot();
    host_updates_.clear();
    guest_updates_.clear();
    Require(host_client_->Resend(expected.key.id), "Host resend failed");
    Pump([&] {
      return CountReceipt(host_updates_, kHost, expected.key.id,
                          expected.state) == 1;
    });
    Require(EncodedReceipt(Receipt(kHost, expected.key.id)) ==
                EncodedReceipt(expected),
            "Host replay returned a stale receipt");
    CheckUnchanged(before);
  }

  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：player：玩家身份；definition：卡牌定义编号；enemy：是否当前敌人。
    返 回 值：当前发布状态的快照副本。
    说    明：处理过程中调用 Snapshot、Send、FindCard。
   ***************************************************************************/
  battle::BattleSnapshot Play(battle::PlayerId player,
                              battle::CardDefinitionId definition, bool enemy) {
    const auto snap = Snapshot();
    std::vector<battle::EntityId> targets;
    if (enemy) targets.push_back(snap.enemies.at(0).combatant.id);
    return Send(player,
                battle::PlayCardCommand{FindCard(snap, player, definition).id,
                                        std::move(targets)});
  }
  /***************************************************************************
    函数名称：CountHostEvents
    功    能：取得数量房主事件。
    输入参数：无。
    返 回 值：数量房主事件。
    说    明：以 CountEvents<Event>(host_updates_) 为依据。
   ***************************************************************************/
  template <typename Event>
  std::size_t CountHostEvents() const {
    return CountEvents<Event>(host_updates_);
  }

  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：无。
    返 回 值：战斗事件列表的引用。
    说    明：以 OnlyFrame(host_updates_).events 为依据。
   ***************************************************************************/
  const std::vector<battle::BattleEvent>& Events() const {
    return OnlyFrame(host_updates_).events;
  }

  /***************************************************************************
    函数名称：Settle
    功    能：通过D的HostAdventure提交真实终局与一次性奖励。
    输入参数：snapshot：实际房主终局。
    返 回 值：无。
    说    明：这验证房主奖励写回；不声称访客已经具备远程选奖励消息。
   ***************************************************************************/
  void Settle(const battle::BattleSnapshot& snapshot) {
    Require(adventure_.ApplyTerminal(snapshot) &&
                !adventure_.ApplyTerminal(snapshot),
            "Online terminal not idempotent");
    const std::vector<battle::DeckEntry> offers{{kReward, true}};
    Require(adventure_.ChooseReward(protocol::BattleId{100},
                                    protocol::kHostPlayer, offers, 0) &&
                !adventure_.ChooseReward(protocol::BattleId{100},
                                         protocol::kHostPlayer, offers, 0) &&
                adventure_.ChooseReward(protocol::BattleId{100},
                                        protocol::kGuestPlayer, offers,
                                        std::nullopt),
            "Online host reward writeback failed");
    const auto players = adventure_.Players();
    Require(players.at(0).permanentDeck.size() == 4 &&
                players.at(1).permanentDeck.size() == 2 &&
                players.at(0).permanentDeck.back().definition ==
                    network::ToProtocol(kReward) &&
                players.at(0).permanentDeck.back().upgraded &&
                adventure_.CompletedRooms().size() == 1,
            "Online adventure permanent records wrong");
  }

 private:
  /***************************************************************************
    函数名称：CheckUnchanged
    功    能：验证未变化的行为。
    输入参数：before：变化前的数据。
    返 回 值：无。
    说    明：处理过程中调用 Require、EncodedSnapshot、Snapshot。
   ***************************************************************************/
  void CheckUnchanged(const battle::BattleSnapshot& before) const {
    for (const auto& update : host_updates_)
      Require(!update.frame, "Unexpected host frame");
    for (const auto& update : guest_updates_)
      Require(!update.frame, "Unexpected guest frame");
    Require(EncodedSnapshot(Snapshot()) == EncodedSnapshot(before),
            "Rejected/replayed command mutated state");
  }

  /***************************************************************************
    函数名称：SyncedAfter
    功    能：已同步之后。
    输入参数：previous：上一。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 host_client_->latestSnapshot、guest_->latestSnapshot。
   ***************************************************************************/
  bool SyncedAfter(battle::BattleVersion previous) const {
    const auto a = host_client_->latestSnapshot();
    const auto b = guest_->latestSnapshot();
    return a && b && a->stamp.battle == battle::BattleId{100} &&
           b->stamp.battle == a->stamp.battle && a->stamp.version > previous &&
           b->stamp.version == a->stamp.version;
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
        std::chrono::steady_clock::now() + std::chrono::seconds(4);
    do {
      host_client_->Poll();
      guest_->Poll();
      for (auto& u : host_client_->pollUpdates())
        host_updates_.push_back(std::move(u));
      for (auto& u : guest_->pollUpdates())
        guest_updates_.push_back(std::move(u));
      for (const auto& u : host_updates_)
        Require(!u.stopped, "Host technical stop");
      for (const auto& u : guest_updates_)
        Require(!u.stopped, "Guest technical stop");
      if (done()) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    std::cerr << "Host: " << host_->LastError()
              << " Guest: " << guest_->LastError() << '\n';
    for (const auto& u : host_updates_)
      for (const auto& r : u.results)
        std::cerr << "Host receipt error=" << static_cast<int>(r.error) << '\n';
    for (const auto& u : guest_updates_)
      for (const auto& r : u.results)
        std::cerr << "Guest receipt error=" << static_cast<int>(r.error)
                  << '\n';
    throw std::runtime_error(
        "Timed out waiting for matching real TCP frames/receipts");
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
  函数名称：CheckOnlinePlayerAbilities
  功    能：验证联机玩家能力的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::CardId、MakePlayer、pair.Start。
 ***************************************************************************/
void CheckOnlinePlayerAbilities() {
  /***************************************************************************
    类型名称：Ability
    功    能：为能力定义类型别名。
    说    明：对应 battle::PlayerAbility，用于测试中的能力。
   ***************************************************************************/
  using Ability = battle::PlayerAbility;
  constexpr auto guard = content::CardId(content::CardPool::Ronin, 211);
  constexpr auto flow = content::CardId(content::CardPool::Ronin, 308);
  constexpr auto bomb = content::CardId(content::CardPool::Colorless, 17);
  IntegrationRegistry registry(500, 20);
  OnlinePair pair(registry, {MakePlayer(kHost, {{guard}, {flow}, {flow, true}}),
                             MakePlayer(kGuest, {{bomb}, {kDefend}})});
  pair.Start(kEnemy);
  const auto playFlow = [&](bool upgraded) {
    const auto snap = pair.Snapshot();
    const auto& hand = FindPlayer(snap, kHost).hand;
    const auto it =
        std::find_if(hand.begin(), hand.end(), [&](const auto& card) {
          return card.definition == flow && card.upgraded == upgraded;
        });
    Require(it != hand.end(), "Missing requested Flow form");
    pair.Send(kHost, battle::PlayCardCommand{it->id, {}});
  };
  pair.RequirePlayerAbility(kHost, Ability::FocusGuard, 0);
  pair.RequirePlayerAbility(kGuest, Ability::EndBomb, 0);
  pair.Play(kHost, guard, false);
  playFlow(false);
  pair.RequirePlayerAbility(kHost, Ability::FocusGuard, 1, 1);
  pair.RequirePlayerAbility(kHost, Ability::RoninFlow, 4);
  playFlow(true);
  pair.RequirePlayerAbility(kHost, Ability::RoninFlow, 3);
  pair.Play(kGuest, bomb, false);
  pair.RequirePlayerAbility(kGuest, Ability::EndBomb, 40, 3);
  pair.Send(kHost, battle::EndTurnCommand{});
  pair.RequirePlayerAbility(kHost, Ability::FocusGuard, 1, 1);
  pair.Send(kGuest, battle::EndTurnCommand{});
  pair.RequirePlayerAbility(kHost, Ability::FocusGuard, 0);
  pair.RequirePlayerAbility(kHost, Ability::RoninFlow, 3);
  pair.RequirePlayerAbility(kGuest, Ability::EndBomb, 40, 2);
  Require(
      content::DescribeStatus(battle::PlayerAbilityId(Ability::EndBomb), 40, 2)
              .find("40点伤害") != std::string::npos,
      "Ability tooltip must show the authoritative amount");
}

/***************************************************************************
  函数名称：CheckOnlineRealCards
  功    能：在实际TCP两端执行B的攻击、升级、格挡、中毒及动态规则并胜利。
  输入参数：无。
  返 回 值：无。
  说    明：数值来自当前B的卡牌实现；若后续改平衡或双人倍率，应同步更新预期。
 ***************************************************************************/
void CheckOnlineRealCards() {
  IntegrationRegistry registry(25);
  OnlinePair pair(
      registry,
      {MakePlayer(kHost,
                  {{kStrike, true}, {kDefend, false}, {kBodySlam, false}}),
       MakePlayer(kGuest, {{kPoison, false}, {kGuestStrike, false}})});
  auto snap = pair.Start(kEnemy);
  pair.RequireEnemyNames({"敌人 1"});
  Require(pair.CountHostEvents<battle::CardDrawnEvent>() == 5 &&
              FindPlayer(snap, kHost).hand.size() == 3 &&
              FindPlayer(snap, kGuest).hand.size() == 2,
          "Initial actual card draws differ from deck count");
  std::cout
      << "[PASS] TCP: both seats start with actual B cards and initial events\n";
  snap = pair.Play(kHost, kStrike, true);
  Require(snap.enemies.at(0).combatant.hp == 16 &&
              FindPlayer(snap, kHost).energy == 2 &&
              FindPlayer(snap, kGuest).energy == 3 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 1,
          "Upgraded real strike / independent energy mismatch");
  snap = pair.Play(kGuest, kPoison, true);
  const auto& statuses = snap.enemies.at(0).combatant.statuses;
  Require(snap.enemies.at(0).combatant.hp == 10 &&
              FindPlayer(snap, kGuest).energy == 2 &&
              std::any_of(statuses.begin(), statuses.end(),
                          [](const auto& s) {
                            return s.type == battle::kPoisonStatus &&
                                   s.stacks == 3;
                          }) &&
              std::any_of(statuses.begin(), statuses.end(),
                          [](const auto& s) {
                            return s.type ==
                                       battle::kPoisonDamagePreviewViewStatus &&
                                   s.stacks == 3;
                          }) &&
              pair.CountHostEvents<battle::StatusChangedEvent>() == 1,
          "Actual B poison card or network status mismatch");
  snap = pair.Play(kHost, kDefend, false);
  Require(FindPlayer(snap, kHost).combatant.block == 5 &&
              FindPlayer(snap, kGuest).combatant.block == 0,
          "Real defend changed wrong player or block amount");
  snap = pair.Play(kHost, kBodySlam, true);
  Require(snap.enemies.at(0).combatant.hp == 5 &&
              FindPlayer(snap, kHost).energy == 0 &&
              FindPlayer(snap, kHost).combatant.block == 5,
          "B custom rule did not read actual runtime block");
  std::cout
      << "[PASS] TCP: upgraded strike, poison, defend and dynamic BlockDamage match on both ends\n";
  // 保留一个真实攻击给访客，先核对跨席位 Ready 与撤销，再完成战斗。
  snap = pair.Send(kHost, battle::EndTurnCommand{});
  Require(FindPlayer(snap, kHost).ready && !FindPlayer(snap, kGuest).ready &&
              snap.stamp.round == 1,
          "First Ready incorrectly advanced round");
  snap = pair.Send(kHost, battle::CancelEndTurnCommand{});
  Require(!FindPlayer(snap, kHost).ready && snap.stamp.round == 1,
          "Cancel Ready failed");
  snap = pair.Play(kGuest, kGuestStrike, true);
  Require(snap.outcome == battle::BattleOutcome::Victory &&
              snap.enemies.at(0).combatant.hp == 0 &&
              pair.CountHostEvents<battle::BattleEndedEvent>() == 1,
          "Real visitor attack did not publish terminal victory");
  pair.Settle(snap);
  std::cout
      << "[PASS] TCP: Ready/cancel, real visitor lethal, terminal and host reward writeback\n";
}

/***************************************************************************
  函数名称：CheckStarterChoice
  功    能：检查本人手牌选择、拒绝、恢复及重发。返回实际移出的卡牌实例。
  输入参数：pair：配对；owner：玩家身份；definition：卡牌定义编号；block：格挡值；
            destination：移动后的目标牌区。
  返 回 值：对应的卡牌实例编号。
  说    明：房主重发已完成的原出牌；访客在收到回执前重发出牌和选牌。
 ***************************************************************************/
battle::CardInstanceId CheckStarterChoice(OnlinePair& pair,
                                          battle::PlayerId owner,
                                          battle::CardDefinitionId definition,
                                          int block,
                                          battle::CardZone destination) {
  /***************************************************************************
    类型名称：State
    功    能：为状态定义类型别名。
    说    明：对应 battle::CommandState，用于测试中的状态。
   ***************************************************************************/
  using State = battle::CommandState;
  const auto other = owner == kHost ? kGuest : kHost;
  const auto before = pair.Snapshot();
  const auto card = FindCard(before, owner, definition);
  const auto play = pair.Submit(owner, battle::PlayCardCommand{card.id, {}},
                                State::WaitingForInput, owner == kGuest);
  const auto waiting = pair.Snapshot();
  const auto actor = FindPlayer(waiting, owner);
  const auto& choice = waiting.pendingChoice;
  Require(choice && play.pendingChoice == choice->request &&
              choice->owner == owner &&
              choice->rule.domain == battle::TargetDomain::OwnHand &&
              choice->rule.minCount == 1 && choice->rule.maxCount == 1 &&
              choice->options.size() == actor.hand.size() &&
              choice->cardOptions.size() == actor.hand.size() &&
              !actor.hand.empty() &&
              actor.hand.size() + 1 == FindPlayer(before, owner).hand.size() &&
              card.energyCost == 1 && actor.energy == 2 &&
              actor.combatant.block == block &&
              pair.CountHostEvents<battle::CardPlayedEvent>() == 1 &&
              pair.CountHostEvents<battle::ChoiceRequestedEvent>() == 1,
          "Starter play did not pause with the right cost, block and hand");
  pair.RequireOtherSeatCannotSeeCards(owner, choice->request);
  for (std::size_t i = 0; i < actor.hand.size(); ++i) {
    const auto& option = choice->cardOptions[i];
    const auto& hand = actor.hand[i];
    Require(std::get<battle::CardInstanceId>(choice->options[i]) == hand.id &&
                hand.id != card.id && option.id == hand.id &&
                option.definition == hand.definition &&
                option.energyCost == hand.energyCost &&
                option.upgraded == hand.upgraded,
            "v5 choice options differ from owner's remaining hand");
  }
  const auto selected = choice->cardOptions.back().id;
  const battle::ChooseCardsCommand answer{choice->request, {selected}};
  pair.Submit(other, answer, State::Rejected);
  const auto invalid = pair.Submit(
      owner,
      battle::ChooseCardsCommand{choice->request,
                                 {FindPlayer(waiting, other).hand.at(0).id}},
      State::Rejected);
  const auto reply =
      pair.Submit(owner, answer, State::Resolved, owner == kGuest);
  const auto original = pair.Receipt(owner, play.key.id);
  Require(original.state == State::Resolved &&
              original.error == battle::CommandError::None &&
              original.order == play.order &&
              original.version == reply.version && !original.pendingChoice &&
              !reply.pendingChoice &&
              invalid.nextExpectedSequence == play.nextExpectedSequence + 1 &&
              reply.nextExpectedSequence == invalid.nextExpectedSequence + 1 &&
              original.nextExpectedSequence == reply.nextExpectedSequence,
          "Selection did not resolve both commands exactly once");
  const auto after = pair.Snapshot();
  const auto player = FindPlayer(after, owner);
  Require(!after.pendingChoice &&
              after.phase == battle::BattlePhase::PlayerAction &&
              after.stamp.round == 1 && player.energy == 2 &&
              player.combatant.block == block &&
              player.hand.size() + 1 == actor.hand.size() &&
              std::none_of(player.hand.begin(), player.hand.end(),
                           [&](const auto& c) {
                             return c.id == selected || c.id == card.id;
                           }) &&
              pair.CountHostEvents<battle::CardPlayedEvent>() == 0 &&
              pair.CountHostEvents<battle::CardMovedEvent>() == 2,
          "Selection charged twice or failed to resume play");
  const auto moved = [&](battle::CardInstanceId id, battle::CardZone from,
                         battle::CardZone to) {
    return std::any_of(
        pair.Events().begin(), pair.Events().end(), [&](const auto& event) {
          const auto* move = std::get_if<battle::CardMovedEvent>(&event.data);
          return move && move->player == owner && move->card.id == id &&
                 move->from == from && move->to == to;
        });
  };
  Require(moved(selected, battle::CardZone::Hand, destination) &&
              moved(card.id, battle::CardZone::Resolving,
                    battle::CardZone::Discard),
          "Wrong selected instance or final card zone");
  if (owner == kHost) pair.ReplayHost(original);
  return selected;
}

/***************************************************************************
  函数名称：CheckOnlineStarters
  功    能：三名正式角色中选择猎手、浪人，使用完整初始牌组和初始遗物。
  输入参数：无。
  返 回 值：无。
  说    明：种子2026首轮能同时抽到生存者和预备。由下一轮首抽核对置顶。
 ***************************************************************************/
void CheckOnlineStarters() {
  const auto& registry = content::BattleContent();
  for (const auto& hero : content::Characters()) {
    Require(registry.findCharacter(hero.id) && hero.startingGold == 99,
            "Incomplete character roster");
  }
  const auto* hound = content::FindMonster(101);
  Require(hound, "Missing official opening monster");
  OnlinePair pair(registry, {std::get<battle::PlayerSetup>(content::NewPlayer(
                                 kHost, content::kSilentCharacter)),
                             std::get<battle::PlayerSetup>(content::NewPlayer(
                                 kGuest, content::kRoninCharacter))});
  const auto start = pair.Start(hound->duo.id);
  pair.RequireEnemyNames({hound->name});
  const auto hunter = FindPlayer(start, kHost);
  const auto ronin = FindPlayer(start, kGuest);
  Require(
      hunter.combatant.hp == 70 && hunter.combatant.maxHp == 70 &&
          hunter.energy == 3 && hunter.hand.size() == 7 &&
          hunter.piles.draw == 5 && ronin.combatant.hp == 75 &&
          ronin.combatant.maxHp == 75 && ronin.energy == 3 &&
          ronin.hand.size() == 5 && ronin.piles.draw == 5 &&
          pair.CountHostEvents<battle::CardDrawnEvent>() == 12 &&
          start.enemies.front().combatant.hp == hound->duo.maxHp,
      "Official Silent/Ronin entry, deck sizes or starter relics incorrect");
  CheckStarterChoice(pair, kHost, kSurvivor, 8, battle::CardZone::Discard);
  const auto top =
      CheckStarterChoice(pair, kGuest, kPrepare, 7, battle::CardZone::Draw);
  const auto ready = pair.Send(kHost, battle::EndTurnCommand{});
  Require(FindPlayer(ready, kHost).piles.discard == 2 &&
              FindPlayer(ready, kHost).piles.draw == 5 &&
              FindPlayer(ready, kGuest).piles.discard == 1 &&
              FindPlayer(ready, kGuest).piles.draw == 6,
          "Starter selections changed the wrong pile");
  const auto next = pair.Send(kGuest, battle::EndTurnCommand{});
  const auto host = FindPlayer(next, kHost);
  const auto guest = FindPlayer(next, kGuest);
  Require(next.stamp.round == 2 && host.hand.size() == 5 &&
              guest.combatant.hp == 75 && guest.hand.size() == 6 &&
              guest.hand.front().id == top &&
              pair.CountHostEvents<battle::CardDrawnEvent>() == 11,
          "Wrong draw order, repeated Snake Ring or missing Mind's Eye draw");
  for (const auto& seat : {host, guest}) {
    Require(
        std::count_if(
            pair.Events().begin(), pair.Events().end(),
            [&](const auto& event) {
              const auto* hit =
                  std::get_if<battle::DamageAppliedEvent>(&event.data);
              return hit && hit->source == start.enemies.front().combatant.id &&
                     hit->target == seat.combatant.id &&
                     hit->kind == battle::DamageKind::Attack &&
                     hit->hpLost == 0 && hit->blockAbsorbed == 6;
            }) == 1,
        "The hound must hit both seats; Survivor and Prepare each absorb 6");
  }
  std::cout
      << "[PASS] TCP v8: official Silent/Ronin choices, rejects, replay, resume and next draw\n";
}

/***************************************************************************
  函数名称：CheckOnlineHistory
  功    能：从真实开场抽牌、付血和消耗事件验证两席位的计数互不污染。
  输入参数：无。
  返 回 值：无。
  说    明：访客重发同一出牌命令只应结算一次；使用正式角色及固定测试牌组。
 ***************************************************************************/
void CheckOnlineHistory() {
  constexpr auto murder = content::CardId(content::CardPool::Silent, 303);
  constexpr auto offering = content::CardId(content::CardPool::Ironclad, 313);
  constexpr auto spite = content::CardId(content::CardPool::Ironclad, 210);
  constexpr auto eye = content::CardId(content::CardPool::Ironclad, 220);
  auto hunter = std::get<battle::PlayerSetup>(
      content::NewPlayer(kGuest, content::kSilentCharacter));
  auto warrior = std::get<battle::PlayerSetup>(
      content::NewPlayer(kHost, content::kIroncladCharacter));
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
              FindPlayer(before, kGuest).hand.size() == 7,
          "Host round histories incorrect");
  pair.Submit(
      kGuest,
      battle::PlayCardCommand{FindCard(before, kGuest, murder).id, {target}},
      battle::CommandState::Resolved, true);
  const auto after = pair.Snapshot();
  Require(after.enemies.front().combatant.hp == hp - 15 - 8 &&
              FindPlayer(after, kGuest).energy == 1 &&
              FindPlayer(after, kGuest).piles.discard == 1 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 1,
          "Guest draw history, cost or duplicate command handling incorrect");
  std::cout
      << "[PASS] TCP v8: per-seat draw, HP loss and exhaust histories, guest replay\n";
}

// 用正式卡牌验证 v8 双端的动态报价、禁打、重放和自动子牌选择；不预设手牌顺序。
/***************************************************************************
  函数名称：CheckOnlineCardChains
  功    能：验证联机牌行为链的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::CardId、content::NewPlayer、content::BattleContent。
 ***************************************************************************/
void CheckOnlineCardChains() {
  /***************************************************************************
    类型名称：State
    功    能：为状态定义类型别名。
    说    明：对应 battle::CommandState，用于测试中的状态。
   ***************************************************************************/
  using State = battle::CommandState;
  constexpr auto power = content::CardId(content::CardPool::Ironclad, 230);
  constexpr auto twice = content::CardId(content::CardPool::Ironclad, 314);
  constexpr auto sweep = content::CardId(content::CardPool::Ironclad, 214);
  constexpr auto rhythm = content::CardId(content::CardPool::Ronin, 222);
  constexpr auto dream = content::CardId(content::CardPool::Ronin, 209);
  auto host = std::get<battle::PlayerSetup>(
      content::NewPlayer(kHost, content::kRoninCharacter));
  auto guest = std::get<battle::PlayerSetup>(
      content::NewPlayer(kGuest, content::kIroncladCharacter));
  host.permanentDeck = {
      {kPrepare}, {kPrepare}, {dream, true}, {kDefend}, {kStrike}};
  guest.permanentDeck = {{power}, {twice}, {sweep, true}, {rhythm}};
  OnlinePair pair(content::BattleContent(), {host, guest});
  const auto start = pair.Start(content::DragonDefinition(2)->id);
  const auto hp = start.enemies.front().combatant.hp;
  Require(FindPlayer(start, kGuest).energy == 4 &&
              FindCard(start, kGuest, sweep).energyCost == 4,
          "Drawing Rhythm did not update the guest X quote");
  pair.Submit(kGuest,
              battle::PlayCardCommand{FindCard(start, kGuest, rhythm).id, {}},
              State::Rejected, true);
  const auto installed = pair.Play(kGuest, power, false);
  const auto& piles = FindPlayer(installed, kGuest).piles;
  Require(!piles.exhaust && !piles.discard &&
              FindCard(installed, kGuest, sweep).energyCost == 3,
          "Power entered normal circulation or left a stale X quote");
  const auto ready = pair.Play(kGuest, twice, false);
  const auto x = FindCard(ready, kGuest, sweep);
  Require(x.energyCost == 2, "TCP X cost did not track remaining energy");
  pair.Submit(kGuest, battle::PlayCardCommand{x.id, {}}, State::Resolved, true);
  const auto replay = pair.Snapshot();
  Require(!FindPlayer(replay, kGuest).energy &&
              FindPlayer(replay, kGuest).piles.discard == 2 &&
              replay.enemies.front().combatant.hp == hp - 40 &&
              pair.CountHostEvents<battle::CardPlayedEvent>() == 2 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 4,
          "Guest retransmission repeated payment, damage or disposal");

  const auto top = [&](battle::CardDefinitionId parent,
                       battle::CardDefinitionId selected) {
    const auto play =
        pair.Submit(kHost,
                    battle::PlayCardCommand{
                        FindCard(pair.Snapshot(), kHost, parent).id, {}},
                    State::WaitingForInput);
    const auto wait = pair.Snapshot();
    Require(
        wait.pendingChoice && wait.pendingChoice->owner == kHost &&
            wait.pendingChoice->rule.domain == battle::TargetDomain::OwnHand &&
            play.pendingChoice == wait.pendingChoice->request,
        "Missing owner choice during autoplay");
    battle::ChooseCardsCommand answer{wait.pendingChoice->request,
                                      {FindCard(wait, kHost, selected).id}};
    pair.Submit(kGuest, answer, State::Rejected);
    pair.Submit(kHost, answer, State::Resolved);
    const auto resolved = pair.Receipt(kHost, play.key.id);
    Require(resolved.state == State::Resolved && !resolved.pendingChoice,
            "Stale parent receipt");
    pair.ReplayHost(resolved);
  };
  top(kPrepare, kPrepare);
  top(dream, kStrike);
  const auto end = pair.Snapshot();
  const auto actor = FindPlayer(end, kHost);
  Require(
      !end.pendingChoice && actor.energy == 1 && actor.combatant.block == 14 &&
          actor.piles.discard == 2 && actor.piles.exhaust == 2 &&
          actor.hand.size() == 1 &&
          end.enemies.front().combatant.hp == hp - 46 &&
          FindPlayer(end, kGuest).hand.size() == 1,
      "Autoplay did not resume from the newly selected top card or leaked guest strength");
  std::cout
      << "[PASS] TCP v8: unplayable, power, X replay, nested autoplay choice and retransmission\n";
}

// 样本里含同定义的不同实例。双方同步同一组候选，访客不能代选，房主重发不再抽样。
/***************************************************************************
  函数名称：CheckOnlineDrawSample
  功    能：验证联机抽牌采样的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakePlayer、pair.Start、FindCard。
 ***************************************************************************/
void CheckOnlineDrawSample() {
  /***************************************************************************
    类型名称：State
    功    能：为状态定义类型别名。
    说    明：对应 battle::CommandState，用于测试中的状态。
   ***************************************************************************/
  using State = battle::CommandState;
  IntegrationRegistry registry(500);
  OnlinePair pair(
      registry,
      {MakePlayer(kHost, std::vector<battle::DeckEntry>(10, {kSample, true})),
       MakePlayer(kGuest, {{kDefend, false}})});
  const auto initial = pair.Start(kEnemy);
  const auto card = FindCard(initial, kHost, kSample);
  const auto play = pair.Submit(
      kHost,
      battle::PlayCardCommand{card.id, {initial.enemies.front().combatant.id}},
      State::WaitingForInput);
  const auto waiting = pair.Snapshot();
  const auto& sample = waiting.pendingChoice;
  Require(
      sample && sample->request == play.pendingChoice &&
          sample->owner == kHost &&
          sample->rule.domain == battle::TargetDomain::OwnDraw &&
          sample->rule.minCount == 1 && sample->rule.maxCount == 1 &&
          sample->cardOptions.size() == 3 && sample->options.size() == 3 &&
          FindPlayer(waiting, kHost).energy == 2 &&
          FindPlayer(waiting, kHost).piles.draw == 5 &&
          waiting.enemies.front().combatant.hp == 488 &&
          pair.CountHostEvents<battle::DamageAppliedEvent>() == 1,
      "TCP Seek must pay and attack exactly once before offering a three-instance Draw sample");
  std::set<battle::CardInstanceId> ids;
  const auto hand = FindPlayer(initial, kHost).hand;
  for (std::size_t i = 0; i < sample->cardOptions.size(); ++i) {
    const auto& option = sample->cardOptions[i];
    Require(
        option.definition == kSample && option.upgraded &&
            option.energyCost == 1 &&
            option.id == std::get<battle::CardInstanceId>(sample->options[i]) &&
            ids.insert(option.id).second &&
            std::none_of(hand.begin(), hand.end(),
                         [&](const auto& c) { return c.id == option.id; }),
        "Wrong card view or duplicate instance in TCP draw sample");
  }
  pair.ReplayHost(play);
  const auto selected = sample->cardOptions.back().id;
  const battle::ChooseCardsCommand answer{sample->request, {selected}};
  pair.Submit(kGuest, answer, State::Rejected, true);
  pair.Submit(kHost, battle::ChooseCardsCommand{sample->request, {card.id}},
              State::Rejected);
  pair.Submit(kHost, answer, State::Resolved);
  const auto resolved = pair.Receipt(kHost, play.key.id);
  const auto done = pair.Snapshot();
  const auto player = FindPlayer(done, kHost);
  Require(resolved.state == State::Resolved && resolved.order == play.order &&
              !resolved.pendingChoice && !done.pendingChoice &&
              player.energy == 2 && player.hand.size() == 5 &&
              player.hand.back().id == selected && player.piles.draw == 4 &&
              player.piles.discard == 1 &&
              done.enemies.front().combatant.hp == 488 &&
              pair.CountHostEvents<battle::CardMovedEvent>() == 2 &&
              !pair.CountHostEvents<battle::CardDrawnEvent>() &&
              !pair.CountHostEvents<battle::DamageAppliedEvent>(),
          "TCP Seek resumed with the wrong moves or duplicated effects");
  pair.ReplayHost(resolved);
  std::cout
      << "[PASS] TCP v8: real draw sample, ownership, choice validation and cached retransmission\n";
}

/***************************************************************************
  函数名称：CheckOnlineDragon
  功    能：以正式卡牌在同场打穿双人巨龙两条生命；转阶段的访客命令重发一次。
  输入参数：无。
  返 回 值：无。
  说    明：访客用破击消耗人工制品并击杀；房主的小牌组保证抽到熔化金属。
 ***************************************************************************/
void CheckOnlineDragon() {
  /***************************************************************************
    类型名称：Move
    功    能：为移动定义类型别名。
    说    明：对应 content::DragonMove，用于测试中的移动。
   ***************************************************************************/
  using Move = content::DragonMove;
  constexpr auto armorBreak = content::CardId(content::CardPool::Ironclad, 501);
  constexpr auto coin = content::CardId(content::CardPool::Special, 3);
  constexpr auto molten = content::CardId(content::CardPool::Special, 4);
  constexpr auto burn = content::CardId(content::CardPool::Special, 5);
  const auto* dragon = content::DragonDefinition(2);
  Require(dragon && dragon->maxHp == 333 && dragon->secondPhaseHp == 333,
          "Wrong duo dragon definition");
  auto host = std::get<battle::PlayerSetup>(
      content::NewPlayer(kHost, content::kIroncladCharacter));
  auto guest = std::get<battle::PlayerSetup>(
      content::NewPlayer(kGuest, content::kIroncladCharacter));
  host.hp = host.maxHp = 490;
  guest.hp = guest.maxHp = 500;
  host.permanentDeck = {{kDefend, false}};
  guest.permanentDeck.assign(80, {armorBreak, true});
  OnlinePair pair(content::BattleContent(), {host, guest});
  const auto start = pair.Start(dragon->id);
  pair.RequireEnemyNames({"巨龙"});
  const auto& first = start.enemies.front();
  const auto isMove = [](const battle::BattleSnapshot& state, Move move) {
    const auto& intent = state.enemies.front().intent;
    return intent && intent->moveId == static_cast<std::uint32_t>(move);
  };
  const auto stacks = [](const auto& entity, battle::StatusTypeId type) {
    for (const auto& status : entity.combatant.statuses)
      if (status.type == type) return status.stacks;
    return 0;
  };
  const auto countCards = [](const battle::PlayerView& player,
                             battle::CardDefinitionId card) {
    return static_cast<int>(std::count_if(
        player.hand.begin(), player.hand.end(),
        [&](const auto& face) { return face.definition == card; }));
  };
  const auto nextRound = [&] {
    pair.Send(kHost, battle::EndTurnCommand{});
    return pair.Send(kGuest, battle::EndTurnCommand{});
  };
  const auto playBreaks = [&](int count) {
    for (int i = 0; i < count; ++i) pair.Play(kGuest, armorBreak, true);
  };
  Require(first.phase == 1 && first.combatant.hp == 333 &&
              first.combatant.maxHp == 333 && isMove(start, Move::G1) &&
              stacks(first, battle::kArtifactStatus) == 3,
          "Dragon must open at full HP with G1 and three Artifact");
  for (int remaining = 2; remaining >= 0; --remaining) {
    const auto hit = pair.Play(kGuest, armorBreak, true).enemies.front();
    Require(
        stacks(hit, battle::kArtifactStatus) == remaining &&
            stacks(hit, battle::kVulnerableStatus) == 0,
        "Each of the first three Breaks must spend one Artifact instead of applying Vulnerable");
  }
  Require(isMove(nextRound(), Move::G2),
          "Damaging the first life must advance G1 to G2");
  playBreaks(3);
  Require(isMove(nextRound(), Move::G3), "G2 must advance to G3");
  playBreaks(3);
  Require(isMove(nextRound(), Move::G4), "G3 must advance to G4");
  auto before = nextRound();
  Require(isMove(before, Move::G2), "G4 must advance to G2");
  for (int i = 0; i < 2 && before.enemies.front().combatant.hp +
                                   before.enemies.front().combatant.block >
                               45;
       ++i) {
    before = pair.Play(kGuest, armorBreak, true);
  }
  Require(
      before.enemies.front().phase == 1 &&
          before.enemies.front().combatant.hp > 0 &&
          before.enemies.front().combatant.hp +
                  before.enemies.front().combatant.block <=
              45 &&
          stacks(before.enemies.front(), battle::kStrengthStatus) > 0 &&
          stacks(before.enemies.front(), battle::kVulnerableStatus) > 0,
      "Dragon fixture must reach a lethal hit with phase-one Strength and Vulnerable");
  pair.Submit(kGuest,
              battle::PlayCardCommand{FindCard(before, kGuest, armorBreak).id,
                                      {first.combatant.id}},
              battle::CommandState::Resolved, true);
  const auto second = pair.Snapshot();
  const auto& enemy = second.enemies.front();
  Require(
      second.stamp.battle == start.stamp.battle &&
          second.stamp.round == before.stamp.round && !second.outcome &&
          second.phase == battle::BattlePhase::PlayerAction &&
          enemy.phase == 2 && enemy.combatant.id == first.combatant.id &&
          enemy.combatant.hp == 333 && enemy.combatant.maxHp == 333 &&
          enemy.combatant.block == 0 && isMove(second, Move::W1) &&
          pair.CountHostEvents<battle::EnemyPhaseChangedEvent>() == 1 &&
          pair.CountHostEvents<battle::EnemyDiedEvent>() == 0 &&
          pair.CountHostEvents<battle::BattleEndedEvent>() == 0,
      "Dragon phase change restarted battle, carried over damage or ended battle early");
  for (const auto& event : pair.Events()) {
    if (const auto* phase =
            std::get_if<battle::EnemyPhaseChangedEvent>(&event.data)) {
      Require(phase->enemy == enemy.combatant.id && phase->phase == 2 &&
                  phase->hp == 333 && phase->maxHp == 333,
              "Wrong v5 phase event payload");
    }
  }
  Require(
      stacks(enemy, battle::kDragonTransitionGuardViewStatus) == 1 &&
          stacks(enemy, battle::kVulnerableStatus) == 0 &&
          stacks(enemy, battle::kStrengthStatus) == 0,
      "The phase change must publish guard and clear Vulnerable and Strength");
  const auto card = FindCard(second, kGuest, armorBreak);
  pair.Submit(kGuest, battle::PlayCardCommand{card.id, {first.combatant.id}},
              battle::CommandState::Rejected, false,
              battle::CommandError::InvalidTarget);
  const auto fresh = pair.Send(kHost, battle::EndTurnCommand{});
  for (const auto player : {kHost, kGuest}) {
    Require(
        stacks(FindPlayer(fresh, player), battle::kWeakStatus) == 0 &&
            stacks(FindPlayer(fresh, player), battle::kVulnerableStatus) == 0,
        "Defeating phase one or readying a single seat must not apply W1 debuffs yet");
  }
  const auto next = pair.Send(kGuest, battle::EndTurnCommand{});
  Require(next.stamp.round == second.stamp.round + 1 &&
              isMove(next, Move::W2) &&
              stacks(next.enemies.front(),
                     battle::kDragonTransitionGuardViewStatus) == 0 &&
              pair.CountHostEvents<battle::DamageAppliedEvent>() == 0,
          "W1 must stagger without attacking, then advance to W2");
  for (const auto player : {kHost, kGuest}) {
    const auto seat = FindPlayer(next, player);
    Require(seat.combatant.hp == FindPlayer(second, player).combatant.hp &&
                stacks(seat, battle::kWeakStatus) == 99 &&
                stacks(seat, battle::kVulnerableStatus) == 99,
            "W1 must apply both debuffs, but no damage, to each living seat");
  }
  const auto hostW2 = FindPlayer(next, kHost);
  const int moltenCount = countCards(hostW2, molten);
  Require(moltenCount > 0 && countCards(hostW2, coin) == 0,
          "W1 must transform the host's accumulated Coins into Molten Metal");

  // 手牌结算时的金属与灼烧伤害独立于巨龙攻击。
  const auto checkEnemyHits = [&](const battle::BattleSnapshot& state, int hits,
                                  int damage) {
    for (const auto& player : state.players) {
      int seen = 0;
      for (const auto& event : pair.Events()) {
        const auto* hit = std::get_if<battle::DamageAppliedEvent>(&event.data);
        if (!hit || hit->source != first.combatant.id ||
            hit->target != player.combatant.id)
          continue;
        Require(hit->kind == battle::DamageKind::Attack &&
                    hit->hpLost == damage && hit->blockAbsorbed == 0,
                "Wrong per-hit phase-two attack damage");
        ++seen;
      }
      Require(seen == hits, "Wrong number of dragon attack hits on a seat");
    }
  };
  const auto checkNewBurns = [&](int expected) {
    for (const auto player : {kHost, kGuest}) {
      const auto gained = std::count_if(
          pair.Events().begin(), pair.Events().end(), [&](const auto& event) {
            const auto* changed =
                std::get_if<battle::CardChangedEvent>(&event.data);
            return changed && changed->player == player &&
                   changed->kind == battle::CardChangeKind::Acquired &&
                   changed->card.definition == burn &&
                   changed->zone == battle::CardZone::Hand;
          });
      Require(gained == expected, "Wrong number of new Burns in a seat's hand");
    }
  };
  const auto afterW2 = nextRound();
  Require(
      isMove(afterW2, Move::W3) && FindPlayer(afterW2, kHost).piles.exhaust ==
                                       hostW2.piles.exhaust + moltenCount,
      "W2 must advance to W3 and the host's Ethereal Molten Metal must exhaust");
  checkEnemyHits(afterW2, 1,
                 22);  // 15 base with Vulnerable; phase-one Strength is gone.
  checkNewBurns(1);
  const auto afterW3 = nextRound();
  Require(isMove(afterW3, Move::W4) &&
              afterW3.enemies.front().combatant.block == 30 &&
              stacks(afterW3.enemies.front(), battle::kStrengthStatus) == 3,
          "W3 must add 30 Block and 3 Strength before W4");
  checkEnemyHits(afterW3, 0, 0);
  const auto afterW4 = nextRound();
  Require(isMove(afterW4, Move::W5), "W4 must advance to W5");
  checkEnemyHits(afterW4, 2,
                 16);  // (8 base + 3 Strength) with Vulnerable, per hit.
  checkNewBurns(2);
  auto end = nextRound();
  Require(isMove(end, Move::W2) && end.enemies.front().combatant.block == 30 &&
              stacks(end.enemies.front(), battle::kStrengthStatus) == 6,
          "W5 must add another 30 Block and 3 Strength, then return to W2");
  checkEnemyHits(end, 0, 0);
  for (int round = 0; round < 8 && !end.outcome; ++round) {
    for (int i = 0; i < 3 && !end.outcome; ++i)
      end = pair.Play(kGuest, armorBreak, true);
    if (!end.outcome) end = nextRound();
  }
  Require(end.outcome == battle::BattleOutcome::Victory &&
              end.enemies.front().phase == 2 &&
              end.enemies.front().combatant.id == first.combatant.id &&
              end.enemies.front().combatant.hp == 0 &&
              pair.CountHostEvents<battle::EnemyPhaseChangedEvent>() == 0 &&
              pair.CountHostEvents<battle::EnemyDiedEvent>() == 1 &&
              pair.CountHostEvents<battle::BattleEndedEvent>() == 1,
          "Second dragon life must finish exactly once");
  std::cout
      << "[PASS] TCP: duo dragon purification, guard, stagger, replay and victory\n";
}

/***************************************************************************
  函数名称：CheckOnlineTeammateAid
  功    能：验证联机队友支援的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::CardId、content::NewPlayer、content::BattleContent。
 ***************************************************************************/
void CheckOnlineTeammateAid() {
  using namespace battle;
  constexpr auto blaze = content::CardId(content::CardPool::Ironclad, 402);
  constexpr auto blind = content::CardId(content::CardPool::Colorless, 20);
  auto host = std::get<PlayerSetup>(
      content::NewPlayer(kHost, content::kIroncladCharacter));
  auto guest = std::get<PlayerSetup>(
      content::NewPlayer(kGuest, content::kIroncladCharacter));
  host.permanentDeck = {{blaze, false}, {blind, false}};
  guest.permanentDeck = {{kStrike, false}};
  OnlinePair pair(content::BattleContent(), {host, guest});
  const auto opening =
      pair.Start(content::BossDefinition(content::StageBoss::Medusa, 2)->id);
  const auto ally = FindPlayer(opening, kGuest).combatant.id;
  const auto enemy = opening.enemies.front().combatant.id;
  pair.Send(kHost, PlayCardCommand{FindCard(opening, kHost, blaze).id, {ally}});
  pair.Send(
      kGuest,
      PlayCardCommand{FindCard(pair.Snapshot(), kGuest, kStrike).id, {enemy}});
  const auto aid = [&](bool offensive) {
    std::int64_t sum = 0;
    for (const auto& event : pair.Events()) {
      if (const auto* change =
              std::get_if<AllyAttackAssistEvent>(&event.data)) {
        Require(change->player == kHost,
                "TCP contribution must belong to the supporting seat");
        sum += offensive ? change->bonus : change->prevented;
      }
    }
    return sum;
  };
  Require(
      aid(true) == 5,
      "Shipped Blaze grants exactly five pre-block teammate attack damage over TCP");
  pair.Send(kHost, PlayCardCommand{FindCard(pair.Snapshot(), kHost, blind).id,
                                   {enemy}});
  pair.Send(kHost, EndTurnCommand{});
  pair.Send(kGuest, EndTurnCommand{});
  Require(
      aid(false) == 4,
      "Blind prevents two points on each hit aimed at the other seat, not self");
  std::cout << "[PASS] TCP: true teammate attack aid from Blaze and Blind\n";
}

/***************************************************************************
  函数名称：CheckOnlineDragonCoins
  功    能：验证联机巨龙金币的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::CardId、content::NewPlayer、content::BattleContent。
 ***************************************************************************/
void CheckOnlineDragonCoins() {
  constexpr auto coin = content::CardId(content::CardPool::Special, 3);
  auto host = std::get<battle::PlayerSetup>(
      content::NewPlayer(kHost, content::kIroncladCharacter));
  auto guest = std::get<battle::PlayerSetup>(
      content::NewPlayer(kGuest, content::kIroncladCharacter));
  host.permanentDeck = guest.permanentDeck = {{kDefend, false}};
  OnlinePair pair(content::BattleContent(), {host, guest});
  pair.Start(content::DragonDefinition(2)->id);
  pair.Send(kHost, battle::EndTurnCommand{});
  const auto round = pair.Send(kGuest, battle::EndTurnCommand{});
  for (const auto id : {kHost, kGuest}) {
    const auto& player = FindPlayer(round, id);
    Require(
        player.energy == 6 &&
            std::count_if(player.hand.begin(), player.hand.end(),
                          [&](const auto& card) {
                            return card.definition == coin &&
                                   card.energyCost == 2;
                          }) == 3,
        "G1 must create three Coins without granting Energy until each is drawn");
  }
  Require(
      pair.CountHostEvents<battle::EnergyGainedEvent>() == 6,
      "Each Coin drawn should add exactly one Energy event across both seats");
  const auto before = FindPlayer(round, kGuest);
  const auto spent = pair.Play(kGuest, coin, false);
  const auto& after = FindPlayer(spent, kGuest);
  Require(
      after.energy == before.energy - 2 &&
          after.piles.exhaust == before.piles.exhaust + 1 &&
          after.piles.discard == before.piles.discard &&
          pair.CountHostEvents<battle::EnergyGainedEvent>() == 0,
      "Playing a Coin must spend 2 Energy and exhaust, not grant or create another Coin");
  std::cout << "[PASS] TCP v24: Coin draw Energy and paid exhaust" << std::endl;
}

/***************************************************************************
  函数名称：CheckOnlineMonsterCards
  功    能：验证联机怪物卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::NewPlayer、host.permanentDeck.assign、guest.permanentDeck.assign。
 ***************************************************************************/
void CheckOnlineMonsterCards() {
  auto host = std::get<battle::PlayerSetup>(
      content::NewPlayer(kHost, content::kIroncladCharacter));
  auto guest = std::get<battle::PlayerSetup>(
      content::NewPlayer(kGuest, content::kIroncladCharacter));
  host.hp = host.maxHp = guest.hp = guest.maxHp = 1000;
  host.permanentDeck.assign(3, {kDefend, false});
  guest.permanentDeck.assign(1, {kDefend, false});
  auto shielded = host;
  shielded.relics.push_back(content::CommonRelic(1));
  const auto* beetle = content::FindMonster(103);
  const auto* acid = content::FindMonster(104);
  const auto* doctor = content::FindMonster(223);
  const auto* knight = content::FindMonster(222);
  Require(beetle && acid && doctor && knight,
          "Missing official W03/E05/E06 content");
  {
    OnlinePair pair(content::BattleContent(), {host, guest});
    const auto initial = pair.Start(std::vector{beetle->duo.id, acid->duo.id});
    const auto& attack = initial.enemies[0].intent;
    const auto& debuff = initial.enemies[1].intent;
    const auto a = initial.players[0].combatant.id;
    const auto b = initial.players[1].combatant.id;
    Require(
        attack && attack->targets.size() == 2 &&
            std::count(attack->targets.begin(), attack->targets.end(), a) ==
                1 &&
            std::count(attack->targets.begin(), attack->targets.end(), b) ==
                1 &&
            debuff && debuff->targets.size() == 1,
        "W03 must expand the Beetle's attack but not the Acid Bug's separate debuff");
    pair.Send(kHost, battle::EndTurnCommand{});
    const auto after = pair.Send(kGuest, battle::EndTurnCommand{});
    for (std::size_t i = 0; i < after.players.size(); ++i) {
      const auto& seat = after.players[i].combatant;
      const auto frail = std::count_if(
          seat.statuses.begin(), seat.statuses.end(), [](const auto& status) {
            return status.type == battle::kFrailStatus && status.stacks == 1;
          });
      Require(
          seat.hp == initial.players[i].combatant.hp - 6 &&
              frail == (seat.id == debuff->targets.front()),
          "W03 must hit each living seat for 6 but apply Frail only to its intended target");
    }
  }
  {
    OnlinePair pair(content::BattleContent(), {shielded, guest});
    const auto initial = pair.Start(doctor->duo.id);
    const auto player = FindPlayer(initial, kHost);
    const auto partner = FindPlayer(initial, kGuest);
    Require(
        player.hand.size() == 3 && partner.hand.size() == 1 &&
            partner.hand.front().infection == 1 &&
            std::count_if(
                player.hand.begin(), player.hand.end(),
                [](const auto& card) { return card.infection == 1; }) == 2,
        "Official Plague Doctor must infect each seat independently in the first TCP frame");
    const auto picked =
        std::find_if(player.hand.begin(), player.hand.end(),
                     [](const auto& card) { return card.infection != 0; });
    const auto position =
        static_cast<std::size_t>(picked - player.hand.begin());
    const auto played =
        pair.Send(kHost, battle::PlayCardCommand{picked->id, {}});
    const auto after = FindPlayer(played, kHost);
    Require(
        player.combatant.block == 10 &&
            after.combatant.hp == player.combatant.hp &&
            after.combatant.block == player.combatant.block - 1 + 5 &&
            after.hand.size() == 2,
        "Opening block absorbs one infection damage before the infected Defend settles");
    for (std::size_t i = 0, j = 0; i < player.hand.size(); ++i) {
      if (i == position) continue;
      const bool neighbor = i + 1 == position || i == position + 1;
      Require(
          after.hand[j].id == player.hand[i].id &&
              after.hand[j].infection ==
                  player.hand[i].infection + (neighbor ? 1 : 0),
          "TCP snapshots must publish the captured original neighbors with updated infection");
      ++j;
    }
    Require(
        FindPlayer(played, kGuest).hand[0].infection == 1 &&
            std::any_of(
                pair.Events().begin(), pair.Events().end(),
                [](const auto& event) {
                  const auto* hit =
                      std::get_if<battle::DamageAppliedEvent>(&event.data);
                  return hit && hit->kind == battle::DamageKind::NonAttack &&
                         hit->hpLost == 0 && hit->blockAbsorbed == 1;
                }),
        "TCP frame must carry blockable damage and leave the other seat alone");
    const auto guestPlayed = pair.Play(kGuest, kDefend, false);
    const auto guestAfter = FindPlayer(guestPlayed, kGuest);
    Require(guestAfter.combatant.hp == partner.combatant.hp - 1 &&
                guestAfter.combatant.block == 5 && guestAfter.hand.empty(),
            "Unblocked infection deals damage before the guest gains block");
  }
  {
    host.permanentDeck.assign(5, {kDefend, false});
    guest.permanentDeck.assign(5, {kDefend, false});
    OnlinePair pair(content::BattleContent(), {host, guest});
    auto frame = pair.Start(knight->duo.id);
    const auto assertDeck = [](const auto& snap, std::uint32_t total,
                               int stacks) {
      for (const auto& player : snap.players) {
        Require(
            player.hand.size() == 5 &&
                player.hand.size() + player.piles.draw == total &&
                player.piles.discard == 0 && player.piles.exhaust == 0,
            "TCP snapshot must count the complete shuffled-and-copied deck of each seat");
      }
      const auto& statuses = snap.enemies.front().combatant.statuses;
      for (const auto type :
           {battle::kShatterStatus, battle::kStrengthStatus}) {
        const auto found = std::find_if(
            statuses.begin(), statuses.end(),
            [type](const auto& item) { return item.type == type; });
        const int expected =
            type == battle::kShatterStatus ? stacks : 2 * stacks;
        Require(
            expected == 0
                ? found == statuses.end()
                : found != statuses.end() && found->stacks == expected &&
                      !found->remainingTurns,
            "TCP snapshot must expose persistent shared Shatter and Strength");
      }
    };
    assertDeck(frame, 5, 0);
    const auto endRound = [&] {
      pair.Send(kHost, battle::EndTurnCommand{});
      return pair.Send(kGuest, battle::EndTurnCommand{});
    };
    frame = endRound();
    assertDeck(frame, 10, 2);
    Require(pair.CountHostEvents<battle::PileReshuffledEvent>() == 2,
            "One real shuffle per seat");
    frame = endRound();
    // 先前丢弃的手牌仍在弃牌堆，抽完剩余五张牌时尚未触发再次洗牌。
    Require(frame.players[0].piles.discard == 5 &&
                frame.players[0].piles.draw == 0 &&
                pair.CountHostEvents<battle::PileReshuffledEvent>() == 0,
            "No Shatter until there is a real shuffle");
    frame = endRound();
    assertDeck(frame, 20, 4);
    Require(pair.CountHostEvents<battle::PileReshuffledEvent>() == 2,
            "Second real shuffle doubles again");
  }
  std::cout
      << "[PASS] TCP v8: official E05/E06 pile growth, shared status and per-seat infection\n";
}

/***************************************************************************
  函数名称：CheckOnlineSummonNames
  功    能：验证联机召唤名称的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakePlayer、content::BattleContent、pair.Start。
 ***************************************************************************/
void CheckOnlineSummonNames() {
  auto host = MakePlayer(kHost, {{kStrike, true}, {kStrike, true}});
  auto guest = MakePlayer(kGuest, {{kDefend, false}});
  OnlinePair pair(content::BattleContent(), {host, guest});
  const auto start =
      pair.Start(content::BossLineup(content::StageBoss::Taotie, 2));
  const auto& red = start.enemies[1].combatant;
  const auto& black = start.enemies[2].combatant;
  Require(red.hp == 0 && black.hp == 0,
          "Ores should occupy dormant encounter slots at launch");
  const std::vector<std::string_view> names{"暴食·饕餮", "赤铁矿", "黑曜石"};
  pair.RequireEnemyNames(names);

  pair.Send(kHost, battle::EndTurnCommand{});
  auto after = pair.Send(kGuest, battle::EndTurnCommand{});
  Require(after.enemies[1].combatant.id == red.id &&
              after.enemies[1].combatant.hp > 0 &&
              after.enemies[2].combatant.id == black.id &&
              after.enemies[2].combatant.hp > 0,
          "Summoning must activate the same reserved entity slots");
  pair.RequireEnemyNames(names);

  for (int i = 0; i < 2; ++i) {
    const auto card = FindCard(after, kHost, kStrike);
    after = pair.Send(kHost, battle::PlayCardCommand{card.id, {red.id}});
  }
  Require(
      after.enemies[1].combatant.hp == 0 && after.enemies[2].combatant.hp > 0,
      "Killing a summon must not shift the remaining enemy names");
  pair.RequireEnemyNames(names);
  std::cout
      << "[PASS] TCP: enemy names follow authoritative encounter slots before and after summons\n";
}

/***************************************************************************
  函数名称：CheckBarrelIntentWire
  功    能：验证火药桶意图传输的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::ResolveEncounter、Require、lineup->size。
 ***************************************************************************/
void CheckBarrelIntentWire() {
  const auto lineup =
      content::ResolveEncounter({content::EncounterPool::Strong, 1, 4}, 2);
  Require(lineup && lineup->size() == 3, "Missing official S04 lineup");
  battle::BattleSystem core{content::BattleContent()};
  const auto start =
      core.start({battle::BattleId{1},
                  kSeed,
                  {{kHost, kHero, 1000, 1000, {{kDefend, false}}, {}},
                   {kGuest, kHero, 1000, 1000, {{kDefend, false}}, {}}},
                  *lineup});
  Require(!start.error && start.update.frame && !start.update.stopped,
          "S04 start failed");
  const auto wireSnapshot = [&](unsigned round) {
    std::uint16_t type = 0;
    const auto bytes = protocol::EncodePayload(
        protocol::SnapshotResponseMessage{network::ToProtocol(core.snapshot())},
        &type);
    protocol::Message decoded;
    Require(
        protocol::DecodeMessage(type, bytes.data(), bytes.size(), decoded) ==
                protocol::DecodeStatus::Ok &&
            std::holds_alternative<protocol::SnapshotResponseMessage>(decoded),
        "S04 snapshot codec failed");
    auto snapshot = network::ToBattle(
        std::get<protocol::SnapshotResponseMessage>(decoded).snapshot);
    Require(snapshot.stamp.round == round &&
                snapshot.phase == battle::BattlePhase::PlayerAction,
            "S04 snapshot must show a player round");
    return snapshot;
  };
  const auto cue = [](const auto& snapshot, std::size_t slot) {
    const auto& intent = snapshot.enemies.at(slot).intent;
    if (!intent) return 0u;
    Require(intent->targets.empty() && intent->previews.empty(),
            "S04 sent more than the current intent ID");
    return intent->moveId;
  };
  constexpr auto hidden = 1161u, warning = 1163u, hissing = 1162u;
  auto snapshot = wireSnapshot(1);
  Require(cue(snapshot, 1) == hidden && cue(snapshot, 2) == hidden,
          "S04 sent an early fuse hint");
  std::size_t early = 0;
  for (unsigned round = 2; round <= 6; ++round) {
    for (const auto player : {kHost, kGuest}) {
      const auto update = core.submit(
          player, {core.snapshot().stamp, player, battle::CommandId{round - 1},
                   round - 1, battle::EndTurnCommand{}});
      Require(
          update.frame && !update.stopped && update.results.size() == 1 &&
              update.results.front().state == battle::CommandState::Resolved,
          "S04 EndTurn failed");
    }
    snapshot = wireSnapshot(round);
    if (round == 2) early = cue(snapshot, 1) == warning ? 1 : 2;
    const auto late = 3 - early;
    const auto earlyExpected = round == 2 ? warning : round == 3 ? hissing : 0u;
    const auto lateExpected = round <= 3   ? hidden
                              : round == 4 ? warning
                              : round == 5 ? hissing
                                           : 0u;
    Require(
        cue(snapshot, early) == earlyExpected &&
            cue(snapshot, late) == lateExpected,
        "S04 wire cue appeared at the wrong time or persisted after detonation");
  }
  std::cout
      << "[PASS] S04: snapshot wire carries only the current barrel intent\n";
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行内容网络相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  bool ok = true;
  try {
    ReportStarterReadiness();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] readiness: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckPublishedForms();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] forms: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckLocalAdventure();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] local: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineRealCards();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlinePlayerAbilities();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP player abilities: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineStarters();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP starters: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineHistory();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP history: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineCardChains();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP card chains: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineDrawSample();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP draw sample: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineDragon();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP dragon: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineDragonCoins();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP dragon Coins: " << e.what() << std::endl;
    ok = false;
  }
  try {
    CheckOnlineTeammateAid();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP teammate attack aid: " << e.what() << std::endl;
    ok = false;
  }
  try {
    CheckOnlineMonsterCards();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP monster cards: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineSummonNames();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] TCP enemy names: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckBarrelIntentWire();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] S04 barrel intent: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
