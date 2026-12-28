/***************************************************************************
  文件名称：ReplayRecordsTests.cpp
  功    能：验证回放记录相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleContent、CardCatalog、Characters 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Characters.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Network/ProtocolConversions.h"
#include "Protocol/Codec.h"
#include "Records/Replay.h"

namespace {
namespace fs = std::filesystem;
namespace battle = cts::battle;
namespace content = cts::content;
namespace net = cts::network;
namespace wire = cts::protocol;
namespace records = cts::records;
/***************************************************************************
  类型名称：Bytes
  功    能：为字节定义类型别名。
  说    明：对应 std::vector<std::uint8_t>，用于测试中的字节。
 ***************************************************************************/
using Bytes = std::vector<std::uint8_t>;

constexpr battle::PlayerId kHost{1}, kGuest{2};
constexpr battle::BattleId kBattle{315};
constexpr battle::EnemyDefinitionId kEnemy{9001};
constexpr battle::EnemyPolicyId kPolicy{9001};
constexpr auto kHero = content::kSilentCharacter;
constexpr auto kSurvivor = content::CardId(content::CardPool::Silent, 4);
constexpr auto kStrike = content::CardId(content::CardPool::Silent, 1);
constexpr auto kDefend = content::CardId(content::CardPool::Silent, 2);
constexpr auto kFire =
    static_cast<battle::PotionDefinitionId>(content::PotionId::FirePotion);
constexpr auto kBlock =
    static_cast<battle::PotionDefinitionId>(content::PotionId::BlockPotion);
constexpr auto kEnergy =
    static_cast<battle::PotionDefinitionId>(content::PotionId::EnergyPotion);
constexpr char kRun[] = "replay-fixture";

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；detail：详情。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool condition, const char* detail) {
  if (!condition) throw std::runtime_error(detail);
}

/***************************************************************************
  类型名称：TempDirectory
  功    能：保存临时目录相关的路径。
  说    明：包含 path 字段。
 ***************************************************************************/
struct TempDirectory {
  fs::path path;
  /***************************************************************************
    函数名称：TempDirectory
    功    能：初始化 TempDirectory 对象。
    输入参数：无。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  TempDirectory() {
    const auto time =
        std::chrono::steady_clock::now().time_since_epoch().count();
    for (int i = 0; i < 100; ++i) {
      auto candidate = fs::temp_directory_path() /
                       ("cts-replay-tests-" + std::to_string(time) + "-" +
                        std::to_string(i));
      if (fs::create_directory(candidate)) {
        path = std::move(candidate);
        return;
      }
    }
    throw std::runtime_error("failed to reserve a new isolated test directory");
  }
  /***************************************************************************
    函数名称：~TempDirectory
    功    能：结束 TempDirectory 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 records::FlushReplayWrites、fs::remove_all。
   ***************************************************************************/
  ~TempDirectory() {
    records::FlushReplayWrites();
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }
};

/***************************************************************************
  类型名称：Registry
  功    能：保存注册表相关的角色、敌人。
  说    明：继承 content::CardRegistry, public battle::IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
class Registry final : public content::CardRegistry,
                       public battle::IEnemyPolicy {
 public:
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
    return {};
  }
  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：id：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：以 content::FindPotionBattleDefinition(id) 为依据。
   ***************************************************************************/
  const battle::PotionDefinition* findPotion(
      battle::PotionDefinitionId id) const override {
    return content::FindPotionBattleDefinition(id);
  }
  /***************************************************************************
    函数名称：canHoldPotion
    功    能：判断能否持有药水。
    输入参数：未命名参数：角色定义编号；id：药水定义编号。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：以 findPotion(id) != nullptr 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool canHoldPotion(battle::CharacterDefinitionId,
                     battle::PotionDefinitionId id) const override {
    return findPotion(id) != nullptr;
  }

 private:
  const battle::CharacterDefinition hero_{kHero, 50, 3, 5, {}, {}};
  const battle::EnemyDefinition enemy_{kEnemy, 20, kPolicy};
};

/***************************************************************************
  类型名称：Beat
  功    能：保存击败相关的状态帧、命令封装。
  说    明：包含 frame、envelope 字段。
 ***************************************************************************/
struct Beat {
  battle::BattleFrame frame;
  std::optional<battle::CommandEnvelope> envelope;
};

/***************************************************************************
  类型名称：BattleFixture
  功    能：保存战斗测试环境相关的入场配置、战斗、beats。
  说    明：通过 core、Feed 提供相关操作。
 ***************************************************************************/
struct BattleFixture {
  battle::BattleSetup setup{};
  content::FightStatistics fight{};
  std::vector<Beat> beats;
  std::size_t hostReply = 0, guestWait = 0, guestReply = 0, guestPlay = 0,
              ready = 0, cancel = 0, guestPotion = 0;
  std::size_t ownPotionExplicit = 0, ownPotionImplicit = 0;

  /***************************************************************************
    函数名称：BattleFixture
    功    能：初始化 BattleFixture 对象，接收双人、放弃位于房主选择。
    输入参数：duo：是否双人，默认为 true；abandonAtHostChoice：是否放弃位于房主选择，
              默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 core.start、Check、submit。
   ***************************************************************************/
  explicit BattleFixture(bool duo = true, bool abandonAtHostChoice = false) {
    setup.battle = kBattle;
    setup.seed = 0x10db26feac921743ull;
    setup.players.push_back(
        {kHost,
         kHero,
         50,
         50,
         {{kSurvivor, true}, {kStrike, false}, {kDefend, false}},
         {},
         0,
         {kEnergy, kBlock, kFire, kBlock, kBlock},
         5});
    if (duo)
      setup.players.push_back(
          {kGuest,
           kHero,
           50,
           50,
           {{kSurvivor, false}, {kStrike, true}, {kDefend, false}},
           {},
           0,
           {kBlock, kEnergy},
           3});
    setup.encounter.push_back(kEnemy);
    setup.enemyHitsAllPlayers = duo;
    fight.id = setup.battle;
    fight.stage = 2;
    fight.floor = 7;
    fight.room = content::RoomType::Elite;
    Registry registry;
    battle::BattleSystem core(registry);
    auto start = core.start(setup);
    Check(
        !start.error && !start.update.stopped && start.update.frame.has_value(),
        "real core did not start");
    beats.push_back({std::move(*start.update.frame), std::nullopt});

    battle::ClientSequence nextHost = 1, nextGuest = 1;
    const auto submit = [&](battle::PlayerId player,
                            battle::BattleCommand command) {
      auto& next = player == kHost ? nextHost : nextGuest;
      battle::CommandEnvelope envelope{beats.back().frame.snapshot.stamp,
                                       player, battle::CommandId{next}, next,
                                       std::move(command)};
      ++next;
      auto update = core.submit(player, envelope);
      Check(!update.stopped && update.frame.has_value() &&
                !update.results.empty() &&
                update.results.front().state != battle::CommandState::Rejected,
            "real core did not accept action");
      beats.push_back({std::move(*update.frame), std::move(envelope)});
      return beats.size() - 1;
    };
    const auto card = [&](battle::PlayerId player,
                          battle::CardDefinitionId definition) {
      const auto& hand =
          beats.back().frame.snapshot.players[player == kHost ? 0 : 1].hand;
      const auto found = std::find_if(
          hand.begin(), hand.end(),
          [&](const auto& c) { return c.definition == definition; });
      Check(found != hand.end(), "expected card not present in real hand");
      return found->id;
    };
    const auto select = [&](battle::PlayerId player) {
      submit(player, battle::PlayCardCommand{card(player, kSurvivor), {}});
      const auto& choice = beats.back().frame.snapshot.pendingChoice;
      Check(choice && choice->owner == player && !choice->cardOptions.empty(),
            "expected private card candidates");
      return submit(player, battle::ChooseCardsCommand{
                                choice->request, {card(player, kDefend)}});
    };
    if (abandonAtHostChoice) {
      submit(kHost, battle::PlayCardCommand{card(kHost, kSurvivor), {}});
      Check(beats.back().frame.snapshot.pendingChoice.has_value(),
            "expected host to be waiting for input");
      const auto stopped =
          core.abort(kBattle, battle::BattleStopReason::RoomAborted);
      // 停止通知可能附带清除了选择的副本，该副本不能作为游戏帧写入记录器。
      Check(stopped.stopped == battle::BattleStopReason::RoomAborted,
            "fixture did not stop");
      return;
    }
    hostReply = select(kHost);
    if (duo) {
      guestReply = select(kGuest);
      guestWait = guestReply - 1;
      ready = submit(kHost, battle::EndTurnCommand{});
      cancel = submit(kHost, battle::CancelEndTurnCommand{});
      guestPotion = submit(kGuest, battle::UsePotionCommand{kBlock, {}, 0});
      guestPlay = submit(
          kGuest,
          battle::PlayCardCommand{
              card(kGuest, kStrike),
              {beats.back().frame.snapshot.enemies.front().combatant.id}});
    }
    ownPotionExplicit = submit(kHost, battle::UsePotionCommand{kBlock, {}, 3});
    ownPotionImplicit =
        submit(kHost, battle::UsePotionCommand{kBlock, {}, std::nullopt});
    submit(kHost,
           battle::UsePotionCommand{
               kFire,
               {beats.back().frame.snapshot.enemies.front().combatant.id},
               1});
    Check(beats.back().frame.snapshot.outcome == battle::BattleOutcome::Victory,
          "fixture did not reach victory");
  }

  /***************************************************************************
    函数名称：Feed
    功    能：供给。
    输入参数：recorder：录制器；runId：本局冒险编号，默认为 kRun。
    返 回 值：无。
    说    明：处理过程中调用 recorder.Begin、recorder.Observe。
   ***************************************************************************/
  void Feed(content::ReplayCapture& recorder,
            const std::string& runId = kRun) const {
    recorder.Begin(runId, fight, setup);
    for (const auto& beat : beats)
      recorder.Observe(beat.frame, beat.envelope ? &*beat.envelope : nullptr);
  }
};

/***************************************************************************
  函数名称：Capture
  功    能：获取捕获信息。
  输入参数：root：本轮执行的根行为；fixture：本次用例构造的测试环境；limits：数据大小及数量限制，默认为 {}；
            runId：本局冒险编号，默认为 kRun。
  返 回 值：捕获。
  说    明：处理过程中调用 records::MakeReplayRecorder、fixture.Feed、recorder->Complete。
 ***************************************************************************/
std::uint64_t Capture(const fs::path& root, const BattleFixture& fixture,
                      records::ReplayLimits limits = {},
                      const std::string& runId = kRun) {
  auto recorder = records::MakeReplayRecorder(root, {"test-game", "9"}, limits);
  fixture.Feed(*recorder, runId);
  return recorder->Complete(battle::BattleOutcome::Victory);
}

/***************************************************************************
  函数名称：PublishedFile
  功    能：取得已发布文件。
  输入参数：root：本轮执行的根行为。
  返 回 值：fs路径。
  说    明：处理过程中调用 fs::directory_iterator、entry.path、Check。
 ***************************************************************************/
fs::path PublishedFile(const fs::path& root) {
  fs::path result;
  for (const auto& entry : fs::directory_iterator(root)) {
    if (entry.path().extension() == ".ctsreplay") {
      Check(result.empty(), "expected only one published file");
      result = entry.path();
    }
    Check(entry.path().extension() != ".tmp",
          "unexpected temporary file after drain");
  }
  Check(!result.empty(), "missing published file");
  return result;
}

/***************************************************************************
  函数名称：RoundTrip
  功    能：轮次行程。
  输入参数：root：本轮执行的根行为；source：操作来源。
  返 回 值：无。
  说    明：处理过程中调用 Capture、Check、records::FlushReplayWrites。
 ***************************************************************************/
void RoundTrip(const fs::path& root, const BattleFixture& source) {
  auto fixture = source;
  // 用真实命令覆盖手牌、出牌、移动、选择、结束行动和伤害。为最终帧补充隐藏变化，确保短遭遇也能验证不同归属的私有通知。
  auto& last = fixture.beats.back().frame;
  last.events.push_back(
      {kBattle, last.snapshot.stamp.version, ++last.snapshot.lastEvent,
       battle::PrivateCardChangeEvent{
           {{kHost, battle::CardChangeKind::Acquired, {kStrike, false}},
            {kGuest,
             battle::CardChangeKind::Transformed,
             {kSurvivor, true}}}}});
  const battle::CardView privateCard{battle::CardInstanceId{0xace42}, kDefend,
                                     true, 1};
  last.events.push_back(
      {kBattle, last.snapshot.stamp.version, ++last.snapshot.lastEvent,
       battle::CardChangedEvent{kGuest,
                                battle::CardChangeKind::Acquired,
                                privateCard,
                                battle::CardZone::Hand,
                                {}}});
  const auto attempt = Capture(root, fixture);
  Check(attempt != 0, "real battle failed to queue");
  records::FlushReplayWrites();
  Check(!PublishedFile(root).empty(), "flush did not drain the queued write");
  auto load = records::LoadReplay(root, kRun, kBattle, attempt);
  Check(load.status == records::ReplayStatus::Ready && load.record,
        "could not load recorded battle");
  const auto& replay = *load.record;
  Check(!replay.legacy && !replay.abandoned &&
            replay.gameVersion == "test-game" && replay.contentVersion == "9" &&
            replay.stage == 2 && replay.floor == 7 &&
            replay.viewer == wire::kHostPlayer && replay.seats.size() == 2 &&
            replay.enemies.size() == 1,
        "replay metadata mismatch");
  Check(replay.steps.size() == fixture.beats.size(), "step count mismatch");
  bool publicDamage = false, publicGuestPlay = false;
  for (std::size_t i = 0; i < replay.steps.size(); ++i) {
    const auto& step = replay.steps[i];
    const auto& raw = fixture.beats[i].frame;
    Check(
        step.handCounts ==
            std::vector<std::uint32_t>{
                static_cast<std::uint32_t>(raw.snapshot.players[0].hand.size()),
                static_cast<std::uint32_t>(
                    raw.snapshot.players[1].hand.size())},
        "hand counts must remain explicit and unredacted");
    Check(step.frame.snapshot.players[0].hand.size() == step.handCounts[0] &&
              step.frame.snapshot.players[1].hand.empty() &&
              step.frame.snapshot.players[1].potions.empty() &&
              !step.frame.snapshot.privatePiles,
          "seat projection leaked private data");
    Check(step.frame.events.size() == raw.events.size() &&
              step.frame.snapshot.stamp.version == raw.snapshot.stamp.version,
          "projection changed original frame/event layout");
    for (std::size_t j = 0; j < raw.events.size(); ++j) {
      const auto& original = raw.events[j];
      const auto& event = step.frame.events[j];
      Check(original.sequence == event.sequence &&
                original.version == event.version,
            "event order changed");
      if (std::holds_alternative<battle::DamageAppliedEvent>(original.data)) {
        publicDamage =
            std::holds_alternative<wire::DamageAppliedEvent>(event.data);
        Check(publicDamage, "public damage was removed");
      }
      if (const auto* played =
              std::get_if<battle::CardPlayedEvent>(&original.data);
          played && played->player == kGuest) {
        const auto* visible = std::get_if<wire::CardPlayedEvent>(&event.data);
        Check(visible &&
                  visible->card.definition ==
                      net::ToProtocol(played->card.definition) &&
                  visible->card.id == wire::CardInstanceId{},
              "guest's public play must not leak instance identity");
        publicGuestPlay = true;
      }
      const auto* draw = std::get_if<battle::CardDrawnEvent>(&original.data);
      const auto* move = std::get_if<battle::CardMovedEvent>(&original.data);
      const auto* choice =
          std::get_if<battle::ChoiceRequestedEvent>(&original.data);
      const auto* changed =
          std::get_if<battle::CardChangedEvent>(&original.data);
      if ((draw && draw->player == kGuest) ||
          (move && move->player == kGuest) ||
          (choice && choice->choice.owner == kGuest) ||
          (changed && changed->player == kGuest)) {
        const auto* hidden =
            std::get_if<wire::PrivateCardChangeEvent>(&event.data);
        Check(
            hidden && hidden->outcomes.empty(),
            "private event was not replaced with an empty stable placeholder");
      }
      if (std::holds_alternative<battle::PrivateCardChangeEvent>(
              original.data)) {
        const auto* hidden =
            std::get_if<wire::PrivateCardChangeEvent>(&event.data);
        Check(hidden && hidden->outcomes.size() == 1 &&
                  hidden->outcomes[0].player == wire::kHostPlayer,
              "hidden outcomes were not filtered by owner");
      }
    }
  }
  Check(publicDamage && publicGuestPlay,
        "fixture did not exercise public event preservation");
  Check(replay.steps[fixture.hostReply - 1]
                .frame.snapshot.pendingChoice.has_value() &&
            replay.steps[fixture.hostReply].action.find("防御") !=
                std::string::npos,
        "own card choice was not displayed");
  Check(!replay.steps[fixture.guestWait].frame.snapshot.pendingChoice &&
            replay.steps[fixture.guestReply].action == "席2：完成选择",
        "guest choice metadata is not private");
  Check(replay.steps[fixture.ready].action == "席1：准备结束回合" &&
            replay.steps[fixture.cancel].action == "席1：取消准备",
        "ready metadata mismatch");
  Check(replay.steps[fixture.guestPotion].action.find("格挡药水") !=
                std::string::npos &&
            replay.steps.back().action.find("火焰药水 → 敌人") !=
                std::string::npos &&
            replay.steps.back().frame.snapshot.outcome ==
                wire::BattleOutcome::Victory,
        "terminal potion metadata mismatch");

  const auto checkCard = [&](std::size_t index, wire::PlayerId player,
                             battle::CardDefinitionId definition) {
    const auto& mark = replay.steps[index].markedAction;
    const auto instance = std::get<battle::PlayCardCommand>(
                              fixture.beats[index].envelope->command)
                              .card;
    Check(
        mark && mark->kind == records::ReplayActionKind::Card &&
            mark->player == player &&
            mark->definition == net::ToProtocol(definition) && mark->upgraded &&
            mark->card == (player == replay.viewer ? net::ToProtocol(instance)
                                                   : wire::CardInstanceId{}) &&
            mark->potion == wire::PotionDefinitionId{} && !mark->slot,
        "card marker lost face or exposed instance");
  };
  checkCard(fixture.hostReply - 1, wire::kHostPlayer, kSurvivor);
  checkCard(fixture.guestPlay, wire::kGuestPlayer, kStrike);

  const auto checkPotion = [&](std::size_t index, wire::PlayerId player,
                               battle::PotionDefinitionId potion,
                               std::optional<std::uint32_t> slot) {
    const auto& mark = replay.steps[index].markedAction;
    Check(
        mark && mark->kind == records::ReplayActionKind::Potion &&
            mark->player == player && mark->potion == net::ToProtocol(potion) &&
            mark->slot == slot && !mark->upgraded &&
            mark->card == wire::CardInstanceId{} &&
            mark->definition == wire::CardDefinitionId{},
        "potion marker lost definition, chose the wrong slot, or exposed a guest slot");
  };
  checkPotion(fixture.guestPotion, wire::kGuestPlayer, kBlock, std::nullopt);
  checkPotion(fixture.ownPotionExplicit, wire::kHostPlayer, kBlock, 3u);
  checkPotion(fixture.ownPotionImplicit, wire::kHostPlayer, kBlock, 1u);
  checkPotion(replay.steps.size() - 1, wire::kHostPlayer, kFire, 1u);
  Check(!replay.steps.front().markedAction &&
            !replay.steps[fixture.hostReply].markedAction &&
            !replay.steps[fixture.guestReply].markedAction &&
            !replay.steps[fixture.ready].markedAction &&
            !replay.steps[fixture.cancel].markedAction,
        "non-play commands received an action marker");
}

/***************************************************************************
  函数名称：ReadBytes
  功    能：计算字节中的读取字节。
  输入参数：path：目标文件路径。
  返 回 值：字节。
  说    明：处理过程中调用 Check、in.good、Bytes。
 ***************************************************************************/
Bytes ReadBytes(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  Check(in.good(), "test could not open replay file");
  return Bytes(std::istreambuf_iterator<char>(in),
               std::istreambuf_iterator<char>());
}

/***************************************************************************
  函数名称：WriteBytes
  功    能：写入字节。
  输入参数：path：目标文件路径；bytes：待处理的字节序列。
  返 回 值：无。
  说    明：处理过程中调用 out.write、out.close、Check。
 ***************************************************************************/
void WriteBytes(const fs::path& path, const Bytes& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  out.close();
  Check(out.good(), "test could not write replay file");
}

/***************************************************************************
  函数名称：Read32
  功    能：计算32 位无符号整数中的读取32。
  输入参数：bytes：待处理的字节序列；at：目标位置。
  返 回 值：读取32。
  说    明：供回放记录相关用例使用。
 ***************************************************************************/
std::uint32_t Read32(const Bytes& bytes, std::size_t at) {
  std::uint32_t value = 0;
  for (unsigned i = 0; i < 4; ++i)
    value |= std::uint32_t{bytes.at(at + i)} << (8 * i);
  return value;
}

/***************************************************************************
  函数名称：Write32
  功    能：写入32。
  输入参数：bytes：待处理的字节序列；at：目标位置；value：待处理的值。
  返 回 值：无。
  说    明：供回放记录相关用例使用。
 ***************************************************************************/
void Write32(Bytes& bytes, std::size_t at, std::uint32_t value) {
  for (unsigned i = 0; i < 4; ++i)
    bytes.at(at + i) = static_cast<std::uint8_t>(value >> (8 * i));
}

/***************************************************************************
  函数名称：Rechecksum
  功    能：重算校验值。
  输入参数：bytes：待处理的字节序列。
  返 回 值：无。
  说    明：处理过程中调用 Write32。
 ***************************************************************************/
void Rechecksum(Bytes& bytes) {
  std::uint32_t crc = ~std::uint32_t{0};
  for (std::size_t i = 0; i < bytes.size() - 4; ++i) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
  }
  Write32(bytes, bytes.size() - 4, ~crc);
}

/***************************************************************************
  函数名称：FirstStep
  功    能：取得首个步骤。
  输入参数：bytes：待处理的字节序列。
  返 回 值：首个步骤。
  说    明：处理过程中调用 skipString。
 ***************************************************************************/
std::size_t FirstStep(const Bytes& bytes) {
  std::size_t pos = 16;
  const auto skipString = [&] { pos += 4 + Read32(bytes, pos); };
  skipString();  // 局号
  pos += 8 + 8 + 4 + 4 + 1;
  skipString();  // 游戏版本
  skipString();  // 内容版本
  pos += 8;
  const auto seats = bytes.at(pos++);
  for (unsigned i = 0; i < seats; ++i) {
    pos += 8 + 4;
    skipString();
  }
  const auto enemies = bytes.at(pos++);
  for (unsigned i = 0; i < enemies; ++i) {
    pos += 8 + 4;
    skipString();
  }
  return pos + (bytes.at(8) == 3 ? 1 : 0) + 4;
}

/***************************************************************************
  类型名称：StepLayout
  功    能：保存步骤布局相关的marker位于。
  说    明：包含 markerAt 字段。
 ***************************************************************************/
struct StepLayout {
  std::size_t markerAt, lengthAt, next;
};

/***************************************************************************
  函数名称：V2Step
  功    能：取得V2步骤。
  输入参数：bytes：待处理的字节序列；start：开始；seats：参战席位数。
  返 回 值：步骤布局。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
StepLayout V2Step(const Bytes& bytes, std::size_t start, std::size_t seats) {
  const auto markerAt = start + 4 + Read32(bytes, start);
  auto after = markerAt + 1;
  switch (bytes.at(markerAt)) {
    case 0:
      break;
    case 1:
      after += 8 + 8 + 4 + 1;
      break;
    case 2:
      after += 8 + 4 + 1 + (bytes.at(markerAt + 13) ? 4 : 0);
      break;
    default:
      throw std::runtime_error("unexpected v2 marker tag");
  }
  const auto lengthAt = after + seats * 4;
  return {markerAt, lengthAt, lengthAt + 4 + Read32(bytes, lengthAt)};
}

/***************************************************************************
  函数名称：LegacyFile
  功    能：旧版文件。
  输入参数：root：本轮执行的根行为；fixture：本次用例构造的测试环境。
  返 回 值：无。
  说    明：处理过程中调用 Capture、Check、records::FlushReplayWrites。
 ***************************************************************************/
void LegacyFile(const fs::path& root, const BattleFixture& fixture) {
  const auto attempt = Capture(root, fixture);
  Check(attempt != 0, "legacy conversion fixture did not queue");
  records::FlushReplayWrites();
  const auto path = PublishedFile(root);
  const auto v2 = ReadBytes(path);
  const auto current = records::LoadReplay(root, kRun, kBattle, attempt);
  Check(current.record && !current.record->legacy &&
            !current.record->abandoned && v2.at(8) == 2 && v2.at(9) == 0,
        "expected local replay v2");

  // v1 沿用相同元数据和网络负载，步骤前缀不含标记。
  auto start = FirstStep(v2);
  Bytes v1(v2.begin(), v2.begin() + start);
  for (std::size_t i = 0; i < fixture.beats.size(); ++i) {
    const auto layout = V2Step(v2, start, fixture.setup.players.size());
    v1.insert(v1.end(), v2.begin() + start, v2.begin() + layout.markerAt);
    v1.insert(v1.end(),
              v2.begin() + layout.lengthAt - fixture.setup.players.size() * 4,
              v2.begin() + layout.next);
    start = layout.next;
  }
  Check(start == v2.size() - 4, "v2 step layout did not reach checksum");
  v1[8] = 1;
  v1.resize(v1.size() + 4);
  Write32(v1, 12, static_cast<std::uint32_t>(v1.size() - 20));
  Rechecksum(v1);
  WriteBytes(path, v1);

  const auto load = records::LoadReplay(root, kRun, kBattle, attempt);
  Check(load.status == records::ReplayStatus::Ready && load.record &&
            load.record->legacy && !load.record->abandoned &&
            load.record->steps.size() == current.record->steps.size(),
        "v1 replay did not load as legacy");
  for (std::size_t i = 0; i < load.record->steps.size(); ++i) {
    const auto& old = load.record->steps[i];
    const auto& step = current.record->steps[i];
    Check(!old.markedAction && old.action == step.action &&
              old.handCounts == step.handCounts &&
              old.frame.snapshot.stamp.version ==
                  step.frame.snapshot.stamp.version &&
              old.frame.events.size() == step.frame.events.size(),
          "legacy replay altered a step or guessed a marker");
  }
}

/***************************************************************************
  函数名称：Abandoned
  功    能：已放弃。
  输入参数：root：本轮执行的根行为；finished：完成。
  返 回 值：无。
  说    明：处理过程中调用 records::MakeReplayRecorder、recorder->Begin、Check。
 ***************************************************************************/
void Abandoned(const fs::path& root, const BattleFixture& finished) {
  const BattleFixture stopped(true, true);
  const auto abandonedRoot = root / "abandoned";
  auto recorder = records::MakeReplayRecorder(abandonedRoot);
  recorder->Begin(kRun, stopped.fight, stopped.setup);
  Check(recorder->CompleteAbandoned() == 0,
        "abandonment queued a recording without any observed frame");
  recorder->Begin(kRun, stopped.fight, stopped.setup);
  recorder->Observe(finished.beats.front().frame, nullptr);
  recorder->Observe(finished.beats[2].frame, nullptr);
  Check(recorder->CompleteAbandoned() == 0,
        "abandonment salvaged a stream with a frame gap");
  stopped.Feed(*recorder);
  recorder->Abort();
  Check(recorder->CompleteAbandoned() == 0,
        "discarded recording could still be sealed");
  finished.Feed(*recorder);
  Check(recorder->CompleteAbandoned() == 0,
        "real victory was accepted as abandoned");
  stopped.Feed(*recorder);
  const auto attempt = recorder->CompleteAbandoned();
  Check(attempt != 0 && recorder->CompleteAbandoned() == 0,
        "abandonment did not seal exactly once");
  records::FlushReplayWrites();
  const auto load = records::LoadReplay(abandonedRoot, kRun, kBattle, attempt);
  Check(load.status == records::ReplayStatus::Ready && load.record &&
            load.record->abandoned && !load.record->legacy &&
            load.record->steps.size() == stopped.beats.size(),
        "abandoned replay did not preserve exactly the observed frames");
  const auto& last = load.record->steps.back();
  const auto& observed = stopped.beats.back().frame.snapshot;
  Check(!last.frame.snapshot.outcome &&
            last.frame.snapshot.phase == net::ToProtocol(observed.phase) &&
            last.frame.snapshot.stamp.version == observed.stamp.version &&
            last.frame.snapshot.lastEvent == observed.lastEvent &&
            last.frame.snapshot.pendingChoice &&
            last.frame.snapshot.pendingChoice->owner == wire::kHostPlayer &&
            last.frame.snapshot.pendingChoice->request ==
                net::ToProtocol(observed.pendingChoice->request) &&
            !last.frame.snapshot.pendingChoice->cardOptions.empty() &&
            last.markedAction &&
            last.markedAction->definition == net::ToProtocol(kSurvivor),
        "abandonment rewrote the last real choice frame");

  const auto normalRoot = root / "finished";
  const auto normalAttempt = Capture(normalRoot, finished);
  Check(normalAttempt != 0, "comparison battle failed to queue");
  records::FlushReplayWrites();
  const auto normalPath = PublishedFile(normalRoot);
  const auto current = ReadBytes(normalPath);
  const auto path = PublishedFile(abandonedRoot);
  const auto good = ReadBytes(path);
  const auto first = FirstStep(good);
  const auto reasonAt = first - 5;
  Check(
      good.at(8) == 3 && good.at(9) == 0 && good.at(reasonAt) == 1 &&
          current.at(8) == 2 && good.at(10) == current.at(10) &&
          good.at(11) == current.at(11),
      "abandonment must use local format v3 without changing the payload codec");
  auto normalEnd = FirstStep(current);
  for (std::size_t i = 0; i < stopped.beats.size(); ++i) {
    normalEnd = V2Step(current, normalEnd, finished.setup.players.size()).next;
  }
  Check(std::equal(good.begin() + first, good.end() - 4,
                   current.begin() + FirstStep(current),
                   current.begin() + normalEnd),
        "v3 changed action or payload bytes of the same observed steps");

  const auto reject = [&](const fs::path& replayRoot, const fs::path& file,
                          std::uint64_t key, Bytes bytes) {
    Write32(bytes, 12, static_cast<std::uint32_t>(bytes.size() - 20));
    Rechecksum(bytes);
    WriteBytes(file, bytes);
    const auto invalid = records::LoadReplay(replayRoot, kRun, kBattle, key);
    Check(invalid.status == records::ReplayStatus::Invalid && !invalid.record,
          "invalid termination was accepted");
  };
  auto wrong = good;
  wrong[reasonAt] = 0;
  reject(abandonedRoot, path, attempt, wrong);
  wrong = good;
  wrong[reasonAt] = 0xff;
  reject(abandonedRoot, path, attempt, wrong);
  wrong = good;
  Write32(wrong, first - 4, 0);
  wrong.erase(wrong.begin() + first, wrong.end() - 4);
  reject(abandonedRoot, path, attempt, wrong);
  wrong = good;
  wrong[8] = 2;
  wrong.erase(wrong.begin() + reasonAt);
  reject(abandonedRoot, path, attempt,
         wrong);  // 未结束的前缀不能构成合法的 v2 回放。
  wrong = current;
  wrong[8] = 3;
  wrong.insert(wrong.begin() + FirstStep(current) - 4, 1);
  reject(normalRoot, normalPath, normalAttempt,
         wrong);  // 已获胜的战斗不能改标为放弃。

  auto frame = last.frame;
  const auto seats = stopped.setup.players.size();
  const auto layout = V2Step(good, V2Step(good, first, seats).next, seats);
  frame.events.push_back({frame.snapshot.stamp.battle,
                          frame.snapshot.stamp.version,
                          ++frame.snapshot.lastEvent,
                          wire::PhaseChangedEvent{wire::BattlePhase::Defeat,
                                                  frame.snapshot.stamp.round}});
  const auto invalidPayload =
      wire::EncodePayload(wire::BattleFrameMessage{std::move(frame)}, nullptr);
  wrong = good;
  wrong.erase(wrong.begin() + layout.lengthAt + 4, wrong.begin() + layout.next);
  wrong.insert(wrong.begin() + layout.lengthAt + 4, invalidPayload.begin(),
               invalidPayload.end());
  Write32(wrong, layout.lengthAt,
          static_cast<std::uint32_t>(invalidPayload.size()));
  reject(abandonedRoot, path, attempt,
         wrong);  // 仅出现终局阶段事件也与放弃相矛盾。

  records::ReplayLimits limits;
  limits.battleBytes = good.size() - 1;  // v3 的原因字节也计入容量上限。
  auto limited = records::MakeReplayRecorder(root / "limited", {}, limits);
  stopped.Feed(*limited);
  Check(limited->CompleteAbandoned() == 0,
        "termination reason bypassed the battle size limit");

  const auto openingRoot = root / "opening-only";
  auto opening = records::MakeReplayRecorder(openingRoot);
  opening->Begin(kRun, stopped.fight, stopped.setup);
  opening->Observe(stopped.beats.front().frame, nullptr);
  const auto openingAttempt = opening->CompleteAbandoned();
  records::FlushReplayWrites();
  const auto openingLoad =
      records::LoadReplay(openingRoot, kRun, kBattle, openingAttempt);
  Check(openingAttempt != 0 &&
            openingLoad.status == records::ReplayStatus::Ready &&
            openingLoad.record && openingLoad.record->abandoned &&
            openingLoad.record->steps.size() == 1,
        "a recording with just the real opening frame could not be sealed");
}

/***************************************************************************
  函数名称：BadFiles
  功    能：错误文件。
  输入参数：root：本轮执行的根行为；fixture：本次用例构造的测试环境。
  返 回 值：无。
  说    明：处理过程中调用 Capture、Check、records::FlushReplayWrites。
 ***************************************************************************/
void BadFiles(const fs::path& root, const BattleFixture& fixture) {
  const auto attempt = Capture(root, fixture);
  Check(attempt != 0, "file corruption fixture did not queue");
  records::FlushReplayWrites();
  const auto path = PublishedFile(root);
  const auto good = ReadBytes(path);
  Check(good.size() > 100 &&
            std::string(good.begin(), good.begin() + 8) == "CTSREPLY",
        "wrong file magic");
  Check(
      records::LoadReplay(root, "../replay-fixture", kBattle, attempt).status ==
              records::ReplayStatus::Invalid &&
          records::LoadReplay(root, "x:ads", kBattle, attempt).status ==
              records::ReplayStatus::Invalid &&
          records::LoadReplay(root, "other", kBattle, attempt).status ==
              records::ReplayStatus::Missing,
      "unsafe run ID or wrong identity lookup");
  const auto expect = [&](Bytes wrong, records::ReplayStatus status =
                                           records::ReplayStatus::Invalid) {
    WriteBytes(path, wrong);
    const auto loaded = records::LoadReplay(root, kRun, kBattle, attempt);
    Check(loaded.status == status && !loaded.record,
          "invalid payload must fail closed");
  };
  auto wrong = good;
  wrong[0] ^= 1;
  expect(wrong);
  wrong = good;
  wrong[8] ^= 0x80;
  Rechecksum(wrong);
  expect(wrong, records::ReplayStatus::Unsupported);
  wrong = good;
  wrong[10] ^= 0x80;
  Rechecksum(wrong);
  expect(wrong, records::ReplayStatus::Unsupported);
  wrong = good;
  wrong[12] ^= 1;
  Rechecksum(wrong);
  expect(wrong);
  wrong = good;
  wrong.back() ^= 1;
  expect(wrong);
  wrong = good;
  wrong.pop_back();
  expect(wrong);
  wrong = good;
  wrong.push_back(0);
  expect(wrong);
  wrong = good;
  wrong[20] = 'q';
  Rechecksum(wrong);
  expect(wrong);  // 格式正确，但局号不同。
  wrong = good;
  wrong[20 + std::string(kRun).size()] ^= 1;
  Rechecksum(wrong);
  expect(wrong);  // 战斗不同。
  wrong = good;
  wrong[28 + std::string(kRun).size()] ^= 1;
  Rechecksum(wrong);
  expect(wrong);  // 尝试次数不同。

  const auto first = FirstStep(good);
  const auto seatCount = fixture.setup.players.size();
  const auto opening = V2Step(good, first, seatCount);
  const auto lengthAt = opening.lengthAt;
  const auto firstLength = Read32(good, lengthAt);
  wrong = good;
  wrong[opening.markerAt] = 0xff;
  Rechecksum(wrong);
  expect(wrong);

  // 破坏结构字段后修复校验码，验证标记不能暴露访客标识，也不能与权威帧或先前库存冲突。
  const auto layoutAt = [&](std::size_t index) {
    auto start = first;
    for (std::size_t i = 0; i < index; ++i)
      start = V2Step(good, start, seatCount).next;
    return V2Step(good, start, seatCount);
  };
  const auto guestCard = layoutAt(fixture.guestPlay).markerAt;
  wrong = good;
  wrong[guestCard + 9] = 1;
  Rechecksum(wrong);
  expect(wrong);  // 访客实例。
  wrong = good;
  wrong[guestCard + 21] ^= 1;
  Rechecksum(wrong);
  expect(wrong);  // 升级标志错误。
  const auto guestPotion = layoutAt(fixture.guestPotion).markerAt;
  wrong = good;
  wrong[guestPotion + 13] = 1;
  wrong.insert(wrong.begin() + guestPotion + 14, 4, 0);  // 访客位置。
  Write32(wrong, 12, static_cast<std::uint32_t>(wrong.size() - 20));
  Rechecksum(wrong);
  expect(wrong);
  const auto ownPotion = layoutAt(fixture.ownPotionExplicit).markerAt;
  wrong = good;
  Write32(wrong, ownPotion + 14, 0);
  Rechecksum(wrong);
  expect(wrong);  // 药水不同。
  wrong = good;
  wrong[ownPotion + 13] = 2;
  Rechecksum(wrong);
  expect(wrong);  // 位置标记格式错误。

  wrong = good;
  Write32(wrong, lengthAt, 0xffffffffu);
  Rechecksum(wrong);
  expect(wrong);
  wrong = good;
  wrong[lengthAt + 4 + 8 + 4] = 2;
  Rechecksum(wrong);
  expect(wrong);  // 快照版本不连续。
  wrong = good;
  Write32(wrong, first - 4, 1);
  wrong.erase(wrong.begin() + lengthAt + 4 + firstLength, wrong.end() - 4);
  Write32(wrong, 12, static_cast<std::uint32_t>(wrong.size() - 20));
  Rechecksum(wrong);
  expect(wrong);  // 数据流不完整。

  // 构造编码合法但含访客私有手牌的权威负载，修复全部长度和校验码，读取器仍须拒绝越界访问。
  const auto raw = wire::EncodePayload(
      wire::BattleFrameMessage{net::ToProtocol(fixture.beats.front().frame)},
      nullptr);
  wrong = good;
  const auto payloadStart = lengthAt + 4;
  wrong.erase(wrong.begin() + payloadStart,
              wrong.begin() + payloadStart + firstLength);
  wrong.insert(wrong.begin() + payloadStart, raw.begin(), raw.end());
  Write32(wrong, lengthAt, static_cast<std::uint32_t>(raw.size()));
  Write32(wrong, 12, static_cast<std::uint32_t>(wrong.size() - 20));
  Rechecksum(wrong);
  expect(wrong);
  WriteBytes(path, good);
  Check(records::LoadReplay(root, kRun, kBattle, attempt).status ==
            records::ReplayStatus::Ready,
        "valid fixture not restored after malformed inputs");
}

/***************************************************************************
  函数名称：UnknownActions
  功    能：未知行为。
  输入参数：root：本轮执行的根行为；fixture：本次用例构造的测试环境。
  返 回 值：无。
  说    明：处理过程中调用 Capture、records::FlushReplayWrites、records::LoadReplay。
 ***************************************************************************/
void UnknownActions(const fs::path& root, BattleFixture fixture) {
  // 保留真实帧，传入观察器无法核实细节的命令。
  auto& play = std::get<battle::PlayCardCommand>(
      fixture.beats[fixture.guestPlay].envelope->command);
  play.card = battle::CardInstanceId{0xdeadbeef};
  auto& unknownPotion = std::get<battle::UsePotionCommand>(
      fixture.beats[fixture.guestPotion].envelope->command);
  unknownPotion.potion = battle::PotionDefinitionId{0xdeadbeef};
  auto& wrongSlot = std::get<battle::UsePotionCommand>(
      fixture.beats[fixture.ownPotionExplicit].envelope->command);
  wrongSlot.slot = 0;  // 指定位置的定义错误，其他位置存在合法匹配项。

  const auto attempt = Capture(root, fixture);
  records::FlushReplayWrites();
  const auto load = records::LoadReplay(root, kRun, kBattle, attempt);
  Check(attempt != 0 && load.record,
        "unconfirmed details should not discard a valid replay");
  const auto& steps = load.record->steps;
  Check(!steps[fixture.guestPlay].markedAction &&
            steps[fixture.guestPlay].action.find("打击") == std::string::npos,
        "unmatched play guessed a card from another event");
  Check(!steps[fixture.guestPotion].markedAction &&
            steps[fixture.guestPotion].action == "席2：使用药水",
        "unknown potion got a public definition or name");
  const auto& mark = steps[fixture.ownPotionExplicit].markedAction;
  Check(mark && mark->potion == net::ToProtocol(kBlock) && !mark->slot,
        "unconfirmed explicit slot fell back to an unrelated matching slot");
}

/***************************************************************************
  函数名称：IncompleteAndLimits
  功    能：未完成与限制。
  输入参数：root：本轮执行的根行为；fixture：本次用例构造的测试环境。
  返 回 值：无。
  说    明：处理过程中调用 records::MakeReplayRecorder、recorder->Begin、recorder->Observe。
 ***************************************************************************/
void IncompleteAndLimits(const fs::path& root, const BattleFixture& fixture) {
  auto recorder = records::MakeReplayRecorder(root / "capture");
  recorder->Begin(kRun, fixture.fight, fixture.setup);
  recorder->Observe(fixture.beats.front().frame, nullptr);
  Check(recorder->Complete(battle::BattleOutcome::Victory) == 0,
        "non-terminal recording reported complete");
  fixture.Feed(*recorder);
  recorder->Abort();
  Check(recorder->Complete(battle::BattleOutcome::Victory) == 0,
        "aborted recording reported complete");
  fixture.Feed(*recorder);
  Check(recorder->Complete(battle::BattleOutcome::Defeat) == 0,
        "outcome mismatch reported complete");
  fixture.Feed(*recorder);
  recorder->Observe(fixture.beats.back().frame, nullptr);
  Check(recorder->Complete(battle::BattleOutcome::Victory) == 0,
        "duplicate terminal frame was accepted");
  auto wrong = fixture;
  ++wrong.beats.back().frame.events.front().sequence;
  Check(Capture(root / "sequence", wrong) == 0, "sequence gap accepted");
  wrong = fixture;
  wrong.beats.back().frame.events.front().battle = battle::BattleId{8};
  Check(Capture(root / "identity", wrong) == 0,
        "event from another battle accepted");
  wrong = fixture;
  ++wrong.beats.back().frame.events.front().version;
  Check(Capture(root / "event-version", wrong) == 0,
        "event from another frame accepted");
  wrong = fixture;
  wrong.beats.back().frame.snapshot.players[0].combatant.id =
      battle::EntityId{17};
  Check(Capture(root / "seat", wrong) == 0, "changed seat entity accepted");
  wrong = fixture;
  wrong.beats.back().frame.snapshot.outcome.reset();
  Check(Capture(root / "terminal", wrong) == 0,
        "inconsistent terminal event accepted");
  Check(Capture(root / "path", fixture, {}, "../outside") == 0,
        "unsafe path captured");

  const auto reject = [&](const char* name, const auto& mutate) {
    records::ReplayLimits limits;
    mutate(limits);
    Check(Capture(root / name, fixture, limits) == 0,
          "oversized capture/queue reported complete");
    Check(!fs::exists(root / name), "failed capture must not touch disk");
  };
  reject("battle-limit", [](auto& limits) { limits.battleBytes = 150; });
  reject("frame-size", [](auto& limits) { limits.frameBytes = 64; });
  reject("frames", [](auto& limits) { limits.frames = 1; });
  reject("events", [](auto& limits) { limits.events = 2; });
  reject("batch", [](auto& limits) { limits.eventsPerFrame = 2; });
  reject("queue", [](auto& limits) { limits.queuedBattles = 0; });
  reject("queue-bytes", [](auto& limits) { limits.queuedBytes = 1; });

  records::ReplayLimits limits;
  limits.diskBytes = 1;
  const auto diskAttempt = Capture(root / "disk", fixture, limits);
  Check(diskAttempt != 0, "disk quota must be checked asynchronously");
  records::FlushReplayWrites();
  Check(records::LoadReplay(root / "disk", kRun, kBattle, diskAttempt).status ==
            records::ReplayStatus::Missing,
        "disk quota failure published a partial file");

  const auto existing = Capture(root / "count", fixture);
  records::FlushReplayWrites();
  const auto path = PublishedFile(root / "count");
  const auto before = ReadBytes(path);
  limits = {};
  limits.diskBattles = 1;
  const auto quotaAttempt = Capture(root / "count", fixture, limits);
  records::FlushReplayWrites();
  Check(quotaAttempt != 0 && quotaAttempt != existing &&
            records::LoadReplay(root / "count", kRun, kBattle, quotaAttempt)
                    .status == records::ReplayStatus::Missing &&
            ReadBytes(PublishedFile(root / "count")) == before,
        "disk quota modified the original recording");
  const auto another = Capture(root / "count", fixture);
  records::FlushReplayWrites();
  Check(
      another != 0 && another != existing &&
          records::LoadReplay(root / "count", kRun, kBattle, another).status ==
              records::ReplayStatus::Ready &&
          ReadBytes(path) == before,
      "subsequent attempt lost or replaced the original file");

  const auto blockedRoot = root / "not-a-directory";
  WriteBytes(blockedRoot, {7});
  const auto blocked = Capture(blockedRoot, fixture);
  records::FlushReplayWrites();
  const auto failed = records::LoadReplay(blockedRoot, kRun, kBattle, blocked);
  Check(blocked != 0 && failed.status != records::ReplayStatus::Ready &&
            !failed.record && ReadBytes(blockedRoot) == Bytes{7},
        "write failure was reported as a complete replay");
}

/***************************************************************************
  函数名称：Solo
  功    能：单人。
  输入参数：root：本轮执行的根行为。
  返 回 值：无。
  说    明：处理过程中调用 records::MakeReplayRecorder、fixture.Feed、recorder->Complete。
 ***************************************************************************/
void Solo(const fs::path& root) {
  const BattleFixture fixture(false);
  auto recorder = records::MakeReplayRecorder(root);
  fixture.Feed(*recorder);
  const auto attempt = recorder->Complete(battle::BattleOutcome::Victory);
  recorder.reset();
  records::FlushReplayWrites();
  const auto loaded = records::LoadReplay(root, kRun, kBattle, attempt);
  Check(
      attempt != 0 && loaded.record && loaded.record->seats.size() == 1 &&
          loaded.record->viewer == wire::kHostPlayer &&
          loaded.record->steps[0].handCounts.size() == 1,
      "solo replay failed or lost its queued job when recorder was destroyed");
}
/***************************************************************************
  函数名称：OfficialElite
  功    能：正式精英。
  输入参数：root：本轮执行的根行为。
  返 回 值：无。
  说    明：处理过程中调用 content::ResolveEncounter、Check、lineup->size。
 ***************************************************************************/
void OfficialElite(const fs::path& root) {
  const auto lineup =
      content::ResolveEncounter({content::EncounterPool::Elite, 1, 1}, 1);
  Check(lineup && lineup->size() == 1, "official elite lineup not available");
  constexpr auto chaos = static_cast<battle::PotionDefinitionId>(
      content::PotionId::DistilledChaos);
  constexpr auto strike = content::CardId(content::CardPool::Ironclad, 1);
  constexpr battle::BattleId eliteBattle{401};
  battle::BattleSetup setup{eliteBattle, 991, {}, *lineup};
  setup.players.push_back({kHost,
                           content::kIroncladCharacter,
                           80,
                           80,
                           std::vector<battle::DeckEntry>(10, {strike, true}),
                           {},
                           0,
                           {chaos, kFire, kFire},
                           3});
  content::FightStatistics fight;
  fight.id = eliteBattle;
  fight.stage = 1;
  fight.floor = 6;
  fight.room = content::RoomType::Elite;
  auto recorder = records::MakeReplayRecorder(root);
  battle::BattleSystem core(content::BattleContent());
  auto opened = core.start(setup);
  Check(!opened.error && !opened.update.stopped && opened.update.frame,
        "official elite did not start");
  auto current = std::move(*opened.update.frame);
  recorder->Begin("official-elite", fight, setup);
  recorder->Observe(current, nullptr);
  battle::ClientSequence sequence = 1;
  const auto submit = [&](battle::BattleCommand command) {
    const battle::CommandEnvelope envelope{current.snapshot.stamp, kHost,
                                           battle::CommandId{sequence},
                                           sequence, std::move(command)};
    ++sequence;
    auto update = core.submit(kHost, envelope);
    Check(!update.stopped && update.frame && !update.results.empty() &&
              update.results.front().state == battle::CommandState::Resolved,
          "official elite command did not resolve");
    current = std::move(*update.frame);
    recorder->Observe(current, &envelope);
  };
  const auto target = current.snapshot.enemies.front().combatant.id;
  submit(battle::UsePotionCommand{chaos, {}, 0});
  const auto automatic = current.events;
  const auto automaticPlays =
      std::count_if(automatic.begin(), automatic.end(), [](const auto& event) {
        return std::holds_alternative<battle::CardPlayedEvent>(event.data);
      });
  Check(automaticPlays == 3,
        "official potion did not automatically play three draw-pile cards");
  for (int i = 0; i < 2 && !current.snapshot.outcome; ++i)
    submit(battle::UsePotionCommand{kFire, {target}, 0});
  while (!current.snapshot.outcome && sequence < 20) {
    const auto& player = current.snapshot.players.front();
    if (player.energy > 0 && !player.hand.empty())
      submit(battle::PlayCardCommand{player.hand.front().id, {target}});
    else
      submit(battle::EndTurnCommand{});
  }
  Check(current.snapshot.outcome == battle::BattleOutcome::Victory,
        "official elite did not end in victory");
  const auto attempt = recorder->Complete(battle::BattleOutcome::Victory);
  records::FlushReplayWrites();
  const auto loaded =
      records::LoadReplay(root, "official-elite", eliteBattle, attempt);
  Check(attempt != 0 && loaded.status == records::ReplayStatus::Ready &&
            loaded.record &&
            loaded.record->enemies.front().name == "盲眼矿兽" &&
            loaded.record->steps[1].action.find("蒸馏混沌") !=
                std::string::npos &&
            loaded.record->steps.back().frame.snapshot.outcome ==
                wire::BattleOutcome::Victory,
        "official elite replay did not round-trip");
  const auto& potionStep = loaded.record->steps[1];
  Check(
      potionStep.markedAction &&
          potionStep.markedAction->kind == records::ReplayActionKind::Potion &&
          potionStep.markedAction->potion == net::ToProtocol(chaos) &&
          potionStep.markedAction->slot == 0u,
      "automatic card plays replaced the triggering potion marker");
  const auto& recorded = potionStep.frame.events;
  Check(
      recorded.size() == automatic.size() &&
          std::count_if(recorded.begin(), recorded.end(),
                        [](const auto& event) {
                          return std::holds_alternative<wire::CardPlayedEvent>(
                              event.data);
                        }) == automaticPlays,
      "official automatic play events were not retained");
}

/***************************************************************************
  函数名称：WriteOnExit
  功    能：写入处理退出。
  输入参数：root：本轮执行的根行为。
  返 回 值：写入处理退出。
  说    明：处理过程中调用 Capture、Check、key.close。
 ***************************************************************************/
int WriteOnExit(const fs::path& root) {
  const BattleFixture fixture(false);
  const auto attempt = Capture(root, fixture);
  Check(attempt != 0, "shutdown fixture did not enqueue");
  std::ofstream key(root / "attempt.txt");
  key << attempt;
  key.close();
  Check(key.good(), "could not pass shutdown receipt to parent test");
  return 0;  // 不主动刷新回放写入，验证进程退出时工作线程会清空队列。
}

/***************************************************************************
  函数名称：DrainOnExit
  功    能：排空处理退出。
  输入参数：root：本轮执行的根行为；executable：fs路径参数。
  返 回 值：无。
  说    明：处理过程中调用 fs::create_directory、root.native、Check。
 ***************************************************************************/
void DrainOnExit(const fs::path& root, const fs::path& executable) {
  fs::create_directory(root);
#ifdef _WIN32
  const auto quotedRoot = L"\"" + root.native() + L"\"";
  Check(_wspawnl(_P_WAIT, executable.c_str(), executable.c_str(),
                 L"--write-on-exit", quotedRoot.c_str(),
                 static_cast<const wchar_t*>(nullptr)) == 0,
        "shutdown child failed");
#else
  const auto child = fork();
  Check(child >= 0, "could not start shutdown child");
  if (child == 0) {
    execl(executable.c_str(), executable.c_str(), "--write-on-exit",
          root.c_str(), static_cast<const char*>(nullptr));
    _exit(127);
  }
  int status = 0;
  Check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
            WEXITSTATUS(status) == 0,
        "shutdown child failed");
#endif
  std::uint64_t attempt = 0;
  std::ifstream(root / "attempt.txt") >> attempt;
  Check(attempt != 0 &&
            records::LoadReplay(root, kRun, kBattle, attempt).status ==
                records::ReplayStatus::Ready,
        "static writer shut down without draining the recording");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行回放记录相关的测试用例。
  输入参数：argc：命令行参数个数；argv：命令行参数列表。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main(int argc, char** argv) {
  try {
    if (argc == 3 && std::string(argv[1]) == "--write-on-exit")
      return WriteOnExit(fs::path(argv[2]));
    const TempDirectory temp;
    const BattleFixture fixture;
    RoundTrip(temp.path / "roundtrip", fixture);
    LegacyFile(temp.path / "legacy", fixture);
    Abandoned(temp.path / "termination", fixture);
    BadFiles(temp.path / "malformed", fixture);
    UnknownActions(temp.path / "unknown", fixture);
    IncompleteAndLimits(temp.path, fixture);
    Solo(temp.path / "solo");
    OfficialElite(temp.path / "official");
    DrainOnExit(temp.path / "shutdown", fs::absolute(argv[0]));
    std::cout << "Replay records tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "Replay records tests: " << error.what() << '\n';
    return 1;
  }
}
