/***************************************************************************
  文件名称：AdventureRun.cpp
  功    能：实现管理整局冒险、房间切换、战斗会话和奖励结算。
  调用关系：由 AdventureBattleClient 和房主冒险流程调用，
            使用 EventRun、AdventureResources 和 BattleSystem。
  说    明：战斗中保存入场检查点，终局确认后才将收益写回永久资源。
 ***************************************************************************/
#include "Content/AdventureRun.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <stdexcept>
#include <variant>

#include "Content/Events/EventBenefits.h"

namespace cts::content {
using namespace cts::battle;
namespace {

/***************************************************************************
  函数名称：NewStatistics
  功    能：取得新建统计。
  输入参数：seed：用于复现随机序列的种子；resources：各席位的冒险资源；partial：是否标志参数；
            assisted：是否已辅助。
  返 回 值：整局的统计信息。
  说    明：异常分支抛出 std::invalid_argument。
 ***************************************************************************/
RunStatistics NewStatistics(std::uint64_t seed,
                            const AdventureResources& resources, bool partial,
                            bool assisted) {
  RunStatistics result;
  constexpr char hex[] = "0123456789abcdef";
  std::uniform_int_distribution<std::uint32_t> word;
  std::random_device random;
  result.id.reserve(32);
  for (int i = 0; i < 4; ++i) {
    const auto value = word(random);
    for (int shift = 28; shift >= 0; shift -= 4) {
      result.id.push_back(hex[(value >> shift) & 0xf]);
    }
  }
  result.startedAt = static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
  result.seed = seed;
  result.partial = partial;
  result.assisted = assisted;
  for (const auto& player : resources.Players()) {
    const auto* assets = resources.Assets(player.player);
    if (!assets) throw std::invalid_argument("冒险统计缺少席位资源");
    SeatStatistics seat;
    seat.player = player.player;
    seat.character = assets->character;
    result.seats.push_back(std::move(seat));
  }
  return result;
}

/***************************************************************************
  函数名称：MatchesResources
  功    能：匹配资源。
  输入参数：statistics：本局统计信息；seed：用于复现随机序列的种子；resources：各席位的冒险资源。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 resources.Players。
 ***************************************************************************/
bool MatchesResources(const RunStatistics& statistics, std::uint64_t seed,
                      const AdventureResources& resources) {
  const auto& players = resources.Players();
  return !statistics.id.empty() && !statistics.active &&
         statistics.seed == seed && statistics.seats.size() == players.size() &&
         std::equal(statistics.seats.begin(), statistics.seats.end(),
                    players.begin(), [&](const auto& seat, const auto& player) {
                      const auto* assets = resources.Assets(player.player);
                      return assets && seat.player == player.player &&
                             seat.character == assets->character;
                    });
}

/***************************************************************************
  函数名称：AddContribution
  功    能：添加贡献。
  输入参数：total：总量；change：本次变化。
  返 回 值：无。
  说    明：用于游戏内容中的管理整局冒险、房间切换、战斗会话和奖励结算。
 ***************************************************************************/
void AddContribution(Contribution& total, const Contribution& change) {
  total.damage += change.damage;
  total.enemyBlock += change.enemyBlock;
  total.block += change.block;
  total.taken += change.taken;
  total.healing += change.healing;
  total.plays += change.plays;
  total.downs += change.downs;
  total.allyPrevented += change.allyPrevented;
  total.allyBonus += change.allyBonus;
}

/***************************************************************************
  函数名称：AddCardUsage
  功    能：添加牌使用记录。
  输入参数：cards：参与处理的卡牌集合；card：牌组条目；plays：出牌。
  返 回 值：无。
  说    明：用于游戏内容中的管理整局冒险、房间切换、战斗会话和奖励结算。
 ***************************************************************************/
void AddCardUsage(std::vector<CardUsage>& cards, DeckEntry card,
                  std::uint64_t plays) {
  const auto found =
      std::find_if(cards.begin(), cards.end(), [&](const auto& usage) {
        return usage.card.definition == card.definition &&
               usage.card.upgraded == card.upgraded;
      });
  if (found == cards.end())
    cards.push_back({card, plays});
  else
    found->plays += plays;
}

}  // namespace

/***************************************************************************
  函数名称：AdventureRun::AttemptStatistics::AddTo
  功    能：添加转为。
  输入参数：run：所属的整局冒险统计。
  返 回 值：无。
  说    明：处理过程中调用 AddContribution、AddCardUsage。
 ***************************************************************************/
void AdventureRun::AttemptStatistics::AddTo(RunStatistics& run) const {
  run.unattributed += fight.unattributed;
  for (std::size_t i = 0; i < run.seats.size(); ++i) {
    auto& seat = run.seats[i];
    AddContribution(seat.totals, fight.seats[i]);
    for (const auto& usage : cards[i])
      AddCardUsage(seat.cards, usage.card, usage.plays);
  }
}

/***************************************************************************
  函数名称：AdventureRun::Session::Session
  功    能：为当前房间建立战斗会话。
  输入参数：players：参与本局的玩家列表；core：执行战斗规则的核心对象；battle：战斗场次；room：房间标识；
            enemyHitsAllPlayers：是否让敌方攻击面向所有玩家。
  返 回 值：无。
  说    明：由 Session 提供，使用当前实例的状态。
 ***************************************************************************/
AdventureRun::Session::Session(std::vector<PlayerSetup> players,
                               BattleSystem& core, BattleId battle,
                               RoomType room, bool enemyHitsAllPlayers)
    : game(BattleContent(), std::move(players)),
      content(game, core, enemyHitsAllPlayers),
      id(battle),
      type(room) {}

/***************************************************************************
  函数名称：AdventureRun::AdventureRun
  功    能：按席位、地图及种子建立新冒险。
  输入参数：seats：各席位的角色和初始资源；map：当前章节地图；seed：用于复现随机序列的种子；seen：已见过的条目；
            balance：奖励的数值配置；mode：运行模式；testEncounter：战斗测试使用的指定遭遇；
            enemyHitsAllPlayers：是否让敌方攻击面向所有玩家。
  返 回 值：无。
  说    明：模式决定是否允许指定测试遭遇或教程事件。
 ***************************************************************************/
AdventureRun::AdventureRun(const std::vector<AdventureSeat>& seats,
                           StageMap map, std::uint64_t seed,
                           std::set<EventId> seen, AdventureBalance balance,
                           AdventureMode mode,
                           std::optional<EncounterGroup> testEncounter,
                           bool enemyHitsAllPlayers)
    : seed_(seed),
      resources_(seats, seed),
      rooms_(std::move(map), seed, std::move(seen), true),
      balance_(balance),
      mode_(mode),
      testEncounter_(testEncounter),
      enemyHitsAllPlayers_(enemyHitsAllPlayers) {
  if (testEncounter_ && mode_ != AdventureMode::BattleTest) {
    throw std::invalid_argument("正式冒险不能预定遭遇");
  }
  if (balance.normalGoldMin < 0 ||
      balance.normalGoldMin > balance.normalGoldMax ||
      balance.eliteGoldMin < 0 || balance.eliteGoldMin > balance.eliteGoldMax ||
      balance.normalGoldMax > 1000000 || balance.eliteGoldMax > 1000000 ||
      balance.potionChance < 0 || balance.potionChance > 100) {
    throw std::invalid_argument("冒险经济参数越界");
  }
  resources_.EnterMap(rooms_.Rooms().Map().stage);
  statistics_ =
      NewStatistics(seed_, resources_, false, mode_ != AdventureMode::Campaign);
}

/***************************************************************************
  函数名称：AdventureRun::AdventureRun
  功    能：从检查点恢复冒险。
  输入参数：saved：已保存。
  返 回 值：无。
  说    明：恢复席位资源和房间进度，按需重新进入战斗。
 ***************************************************************************/
AdventureRun::AdventureRun(AdventureCheckpoint saved)
    : seed_(saved.seed),
      resources_(std::move(saved.resources)),
      rooms_(std::move(saved.rooms)),
      battleCleared_(saved.battleCleared),
      won_(saved.won),
      balance_(saved.balance),
      usedBattles_(std::move(saved.usedBattles)),
      retrySeed_(saved.retrySeed) {
  if (saved.statistics && saved.statistics->abandoned) {
    throw std::invalid_argument("已放弃的冒险不能继续");
  }
  if (saved.statistics &&
      MatchesResources(*saved.statistics, seed_, resources_)) {
    statistics_ = std::move(*saved.statistics);
  } else {
    statistics_ = NewStatistics(seed_, resources_, true,
                                saved.statistics && saved.statistics->assisted);
    const auto& players = resources_.Players();
    if (won_)
      statistics_.outcome = BattleOutcome::Victory;
    else if (!players.empty() &&
             std::none_of(players.begin(), players.end(),
                          [](const auto& player) { return player.hp > 0; }))
      statistics_.outcome = BattleOutcome::Defeat;
  }
}

/***************************************************************************
  函数名称：AdventureRun::~AdventureRun
  功    能：结束冒险并停止仍在进行的录制。
  输入参数：无。
  返 回 值：无。
  说    明：析构时调用 AbortReplay。
 ***************************************************************************/
AdventureRun::~AdventureRun() { AbortReplay(); }

/***************************************************************************
  函数名称：AdventureRun::SetReplayCapture
  功    能：替换后续战斗使用的录制器。
  输入参数：capture：用于记录战斗回放的录制器，按值移交所有权。
  返 回 值：无。
  说    明：更换前中止当前录制，传入的独占指针由本局接管。
 ***************************************************************************/
void AdventureRun::SetReplayCapture(
    std::unique_ptr<ReplayCapture> capture) noexcept {
  AbortReplay();
  replayCapture_ = std::move(capture);
}

/***************************************************************************
  函数名称：AdventureRun::AbortReplay
  功    能：中止当前战斗的录制。
  输入参数：无。
  返 回 值：无。
  说    明：在替换录制器或销毁冒险时调用。
 ***************************************************************************/
void AdventureRun::AbortReplay() noexcept {
  if (!replayActive_) return;
  replayActive_ = false;
  replayCapture_->Abort();
}

/***************************************************************************
  函数名称：AdventureRun::StableStatistics
  功    能：生成已确认的整局统计。
  输入参数：无。
  返 回 值：当前统计的副本。
  说    明：与包含当前尝试的 Statistics 区分。
 ***************************************************************************/
RunStatistics AdventureRun::StableStatistics() const {
  auto result = statistics_;
  for (std::size_t i = 0; i < result.seats.size(); ++i) {
    result.seats[i].deck = resources_.Players()[i].deck;
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureRun::Statistics
  功    能：汇总当前冒险的统计信息。
  输入参数：无。
  返 回 值：包含永久牌组和当前尝试的统计副本。
  说    明：未提交的战斗尝试只计入一次。
 ***************************************************************************/
RunStatistics AdventureRun::Statistics() const {
  auto result = StableStatistics();
  if (session_ && session_->statistics) {
    const auto& attempt = *session_->statistics;
    attempt.AddTo(result);
    result.active = attempt.fight;
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureRun::CanAbandon
  功    能：判断当前冒险能否放弃。
  输入参数：无。
  返 回 值：允许放弃时为 true，否则为 false。
  说    明：依据当前局的状态判断。
 ***************************************************************************/
bool AdventureRun::CanAbandon() const {
  // 访客断线期间仍保留两个联机席位。
  if (mode_ != AdventureMode::Campaign || resources_.Players().size() != 1 ||
      enemyHitsAllPlayers_ || won_ || IsTerminalRun(statistics_) ||
      resources_.Players().front().hp <= 0) {
    return false;
  }
  if (!session_ || session_->finished) return true;
  const auto outcome = core_.snapshot().outcome;
  return !outcome || (*outcome == BattleOutcome::Victory &&
                      session_->type != RoomType::Dragon);
}

/***************************************************************************
  函数名称：AdventureRun::Abandon
  功    能：放弃当前单人冒险。
  输入参数：无。
  返 回 值：成功放弃时为 true，否则为 false。
  说    明：跳过当前战斗的结算及待领奖励。
 ***************************************************************************/
bool AdventureRun::Abandon() {
  if (!CanAbandon()) return false;

  auto archived = StableStatistics();
  archived.abandoned = true;
  FightStatistics* fight = nullptr;
  if (session_ && session_->statistics) {
    const auto& attempt = *session_->statistics;
    attempt.AddTo(archived);
    fight = &archived.fights.emplace_back(attempt.fight);
    fight->abandoned = !fight->outcome;
  }
  if (session_ && !session_->finished) {
    // 停止核心并丢弃待处理命令。管理性停止不写入回放，最后一帧游戏画面即为终点。
    core_.abort(session_->id, BattleStopReason::RoomAborted);
  }
  if (replayActive_ && fight) {
    replayActive_ = false;
    fight->replayAttempt = fight->abandoned
                               ? replayCapture_->CompleteAbandoned()
                               : replayCapture_->Complete(*fight->outcome);
  }
  AbortReplay();
  statistics_ = std::move(archived);
  session_.reset();
  entrance_.reset();
  startedSetup_.reset();
  retrySeed_.reset();
  battleCleared_ = false;
  return true;
}

/***************************************************************************
  函数名称：AdventureRun::Checkpoint
  功    能：获取可保存的冒险进度。
  输入参数：无。
  返 回 值：可恢复的检查点，当前阶段不允许保存时为空。
  说    明：战斗中返回入场记录，避免在战后奖励阶段回滚已确认的收益。
 ***************************************************************************/
std::optional<AdventureCheckpoint> AdventureRun::Checkpoint() const {
  if (mode_ == AdventureMode::BattleTest || statistics_.abandoned)
    return std::nullopt;
  if (session_) return session_->finished ? std::nullopt : entrance_;
  return AdventureCheckpoint{seed_,    resources_,   rooms_,
                             balance_, usedBattles_, battleCleared_,
                             won_,     retrySeed_,   StableStatistics()};
}

/***************************************************************************
  函数名称：AdventureRun::PileCards
  功    能：查询当前战斗中指定玩家的牌区。
  输入参数：player：玩家身份；zone：指定的牌区。
  返 回 值：公开卡牌视图列表。
  说    明：委托战斗核心查询，隐藏真实抽牌顺序。
 ***************************************************************************/
std::vector<CardView> AdventureRun::PileCards(PlayerId player,
                                              CardZone zone) const {
  return core_.pileCards(player, zone);
}

/***************************************************************************
  函数名称：AdventureRun::MarkAssisted
  功    能：标记本局使用了辅助操作。
  输入参数：无。
  返 回 值：无。
  说    明：供后续统计识别调试操作。
 ***************************************************************************/
void AdventureRun::MarkAssisted() {
  AbortReplay();
  const auto mark = [](RunStatistics& stats) {
    stats.assisted = true;
    for (auto& fight : stats.fights) fight.replayAttempt = 0;
  };
  mark(statistics_);
  // 回滚本次尝试时仍保留本局使用调试工具的标记。
  if (entrance_ && entrance_->statistics) mark(*entrance_->statistics);
}

/***************************************************************************
  函数名称：AdventureRun::DebugWin
  功    能：触发本地调试胜利。
  输入参数：id：本次战斗的场次编号。
  返 回 值：调试操作产生的战斗更新。
  说    明：仅用于本地调试，不作为联机命令。
 ***************************************************************************/
battle::BattleUpdate AdventureRun::DebugWin(battle::BattleId id) {
  if (statistics_.abandoned || mode_ == AdventureMode::Tutorial || !session_ ||
      session_->id != id)
    return {};
  auto update = core_.debugWin(id);
  if (update.frame || update.stopped) MarkAssisted();
  RecordBattleUpdate(update);
  return update;
}

/***************************************************************************
  函数名称：AdventureRun::DebugAddGold
  功    能：为当前冒险增加调试金币。
  输入参数：amount：增减的金币数量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：本地调试入口，区别于商店和战斗奖励。
 ***************************************************************************/
bool AdventureRun::DebugAddGold(int amount) {
  if (statistics_.abandoned || mode_ != AdventureMode::Campaign ||
      amount <= 0 || !resources_.Ready() || resources_.Players().empty())
    return false;
  auto& player = resources_.players_.front();
  const int added =
      std::min(amount, std::numeric_limits<int>::max() - player.gold);
  if (session_ && !session_->finished)
    core_.debugAddGold(session_->id, player.player, added);
  player.gold += added;
  MarkAssisted();
  return true;
}

/***************************************************************************
  函数名称：AdventureRun::CurrentRoomNeedsResume
  功    能：判断读档后是否需要重新进入当前战斗房间。
  输入参数：无。
  返 回 值：当前房间尚有未完成战斗时为 true。
  说    明：由房间进度决定恢复入口。
 ***************************************************************************/
bool AdventureRun::CurrentRoomNeedsResume() const {
  if (statistics_.abandoned || mode_ == AdventureMode::BattleTest || won_ ||
      !resources_.Ready())
    return false;
  const auto node = rooms_.Rooms().Current();
  if (!node) return false;
  const auto room = rooms_.Rooms().Visited(*node);
  if (!room) return false;
  switch (room->type) {
    case RoomType::Monster:
    case RoomType::Elite:
    case RoomType::Boss:
    case RoomType::Dragon:
      return !battleCleared_;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：AdventureRun::CanLeave
  功    能：判断当前房间是否允许离开。
  输入参数：无。
  返 回 值：允许进入下一节点时为 true，否则为 false。
  说    明：入房和章节切换都依赖此检查。
 ***************************************************************************/
bool AdventureRun::CanLeave() const {
  if (statistics_.abandoned || session_ || won_ || !resources_.Ready() ||
      RequiresBossChoice())
    return false;
  const auto node = rooms_.Rooms().Current();
  if (!node) return true;
  const auto room = *rooms_.Rooms().Visited(*node);
  switch (room.type) {
    case RoomType::Event:
      return rooms_.Current() && rooms_.Current()->phase == EventPhase::Done;
    case RoomType::Elite:
      if (!battleCleared_) return false;
      [[fallthrough]];
    case RoomType::Chest:
      for (const auto& player : resources_.Players()) {
        const auto& offers = resources_.Assets(player.player)->relicOffers;
        const auto offer = offers.find({rooms_.Rooms().Map().stage, *node});
        if (offer == offers.end() || !offer->second.closed) return false;
      }
      return true;
    case RoomType::Monster:
    case RoomType::Boss:
      return battleCleared_;
    case RoomType::Dragon:
      return false;
    default:
      return true;
  }
}

/***************************************************************************
  函数名称：AdventureRun::Enter
  功    能：尝试进入地图上指定的房间。
  输入参数：node：当前章节的房间编号。
  返 回 值：实际进入的房间结果，不能进入时为空。
  说    明：移动前检查当前房间是否允许离开。
 ***************************************************************************/
std::optional<RoomResult> AdventureRun::Enter(MapNodeId node) {
  return EnterRoom(node, std::nullopt);
}

/***************************************************************************
  函数名称：AdventureRun::EnterTutorialEvent
  功    能：在教程中进入指定事件房间。
  输入参数：node：当前章节的房间编号；event：当前事件。
  返 回 值：房间结果，模式、节点或事件不符合要求时为空。
  说    明：只允许教程流程指定事件。
 ***************************************************************************/
std::optional<RoomResult> AdventureRun::EnterTutorialEvent(MapNodeId node,
                                                           EventId event) {
  if (mode_ != AdventureMode::Tutorial) return std::nullopt;
  return EnterRoom(node, event);
}

/***************************************************************************
  函数名称：AdventureRun::EnterRoom
  功    能：核对地图进度并进入房间。
  输入参数：node：当前章节的房间编号；fixedEvent：预先指定的事件。
  返 回 值：本次房间结果，无法进入时为空。
  说    明：建立新的房间及资源状态后再写回本局。
 ***************************************************************************/
std::optional<RoomResult> AdventureRun::EnterRoom(
    MapNodeId node, std::optional<EventId> fixedEvent) {
  if (statistics_.abandoned) return std::nullopt;
  if (rooms_.Rooms().Current() == node) return rooms_.Rooms().Visited(node);
  if (!CanLeave()) return std::nullopt;
  auto next = rooms_;
  auto resources = resources_;
  const auto& map = rooms_.Rooms().Map();
  if (node >= map.nodes.size()) return std::nullopt;
  const auto& target = map.nodes[node];
  if (mode_ == AdventureMode::BattleTest) {
    if (node != 0 || map.nodes.size() != 1 || target.floor != 1)
      return std::nullopt;
    if (testEncounter_) {
      const auto type = testEncounter_->pool == EncounterPool::Elite
                            ? RoomType::Elite
                            : RoomType::Monster;
      if (target.type != type || testEncounter_->stage != map.stage ||
          !FindMonsterEncounter(*testEncounter_)) {
        return std::nullopt;
      }
    } else if (target.type != RoomType::Boss &&
               target.type != RoomType::Dragon) {
      return std::nullopt;
    }
  }
  resources.RefreshEventRelics(map.stage, target.floor);
  const auto room =
      next.Enter(node, resources.Players(), testEncounter_, fixedEvent);
  if (!room ||
      (room->type == RoomType::Campfire && !resources.ArriveCampfire(next))) {
    return std::nullopt;
  }
  for (auto& p : resources.players_) {
    const auto& assets = resources.assets_.at(p.player);
    const auto& owned = assets.relics;
    if (!assets.spentInShop && p.canGainGold && owned.count(CommonRelic(36))) {
      p.gold += std::min(12, std::numeric_limits<int>::max() - p.gold);
    }
    if (map.nodes[node].type == RoomType::Event &&
        owned.count(UncommonRelic(29))) {
      p.hp += std::min(5, p.maxHp - p.hp);
    }
    if (room->type == RoomType::Shop && owned.count(CommonRelic(18))) {
      p.hp += std::min(15, p.maxHp - p.hp);
    }
  }
  if (room->type == RoomType::Shop && !PrepareShop(resources, map.stage, node))
    return std::nullopt;
  if (room->type == RoomType::Shop || room->type == RoomType::Chest) {
    const auto source =
        room->type == RoomType::Shop ? RelicRoom::Shop : RelicRoom::Chest;
    for (const auto& p : resources.Players()) {
      if (!resources.OpenRelics(next, p.player, source)) return std::nullopt;
    }
  }
  rooms_ = std::move(next);
  resources_ = std::move(resources);
  battleCleared_ = false;
  return room;
}

/***************************************************************************
  函数名称：AdventureRun::AdvanceStage
  功    能：切换到下一章节的地图。
  输入参数：map：当前章节地图。
  返 回 值：成功切换时为 true，否则为 false。
  说    明：要求当前首领房已完成，下一章编号连续且地图非空。
 ***************************************************************************/
bool AdventureRun::AdvanceStage(StageMap map) {
  const auto& current = rooms_.Rooms();
  if (!CanLeave() || !current.Current() || !battleCleared_ ||
      map.stage != current.Map().stage + 1 || map.stage > 4 ||
      map.nodes.empty() ||
      current.Visited(*current.Current())->type != RoomType::Boss) {
    return false;
  }
  rooms_ = EventRun(std::move(map), seed_, rooms_.Seen(), true);
  resources_.EnterMap(rooms_.Rooms().Map().stage);
  battleCleared_ = false;
  return true;
}

/***************************************************************************
  函数名称：AdventureRun::Vote
  功    能：登记指定席位的事件选项。
  输入参数：player：玩家身份；option：选项下标。
  返 回 值：投票被接受时为 true，否则为 false。
  说    明：仅在冒险未放弃、无战斗会话且资源已准备时受理。
 ***************************************************************************/
bool AdventureRun::Vote(PlayerId player, std::size_t option) {
  return !statistics_.abandoned && !session_ && resources_.Ready() &&
         rooms_.Choose(player, option, resources_.Players());
}

/***************************************************************************
  函数名称：AdventureRun::SettleEvent
  功    能：将事件结果写入席位资源。
  输入参数：targets：按选择顺序提供的目标集合；tradeIns：本次交易交出的遗物。
  返 回 值：结算成功时为 true，否则为 false。
  说    明：事件导致战败时同步更新整局统计。
 ***************************************************************************/
bool AdventureRun::SettleEvent(const EventTargets& targets,
                               const EventRelicTargets& tradeIns) {
  if (statistics_.abandoned || session_ ||
      !resources_.SettleEvent(rooms_, targets, tradeIns))
    return false;
  if (const auto* event = rooms_.Current();
      event && event->phase == EventPhase::Defeat) {
    statistics_.outcome = BattleOutcome::Defeat;
  }
  return true;
}

/***************************************************************************
  函数名称：AdventureRun::ChooseEventCard
  功    能：处理事件奖励中的选牌。
  输入参数：event：当前事件；player：玩家身份；group：当前处理的组号；selected：已选中的条目。
  返 回 值：选牌被接受时为 true，否则为 false。
  说    明：由资源对象核对事件、席位和奖励组。
 ***************************************************************************/
bool AdventureRun::ChooseEventCard(EventId event, PlayerId player,
                                   std::size_t group,
                                   std::optional<std::size_t> selected) {
  return !statistics_.abandoned && !session_ &&
         resources_.ChooseEventCard(event, player, group, selected);
}

/***************************************************************************
  函数名称：AdventureRun::Camp
  功    能：执行指定玩家的火堆操作。
  输入参数：player：玩家身份；action：选择的火堆操作；target：目标条目的下标。
  返 回 值：执行成功时为 true，否则为 false。
  说    明：无在途战斗时交给资源层处理。
 ***************************************************************************/
bool AdventureRun::Camp(PlayerId player, CampAction action,
                        std::optional<std::size_t> target) {
  return !statistics_.abandoned && !session_ &&
         resources_.UseCampfire(rooms_, player, action, target);
}

/***************************************************************************
  函数名称：AdventureRun::DiscardPotion
  功    能：从指定席位的库存中移除药水。
  输入参数：player：玩家身份；slot：目标槽位的索引。
  返 回 值：槽位有效且成功移除时为 true，否则为 false。
  说    明：仅在冒险未结束且没有战斗会话时处理。
 ***************************************************************************/
bool AdventureRun::DiscardPotion(PlayerId player, std::size_t slot) {
  auto assets = resources_.assets_.find(player);
  return !statistics_.abandoned && !session_ && !won_ &&
         assets != resources_.assets_.end() &&
         assets->second.potions.Consume(slot);
}

/***************************************************************************
  函数名称：AdventureRun::OfferPotion
  功    能：登记指定玩家待领取的药水。
  输入参数：player：玩家身份；id：药水编号。
  返 回 值：登记成功时为 true，否则为 false。
  说    明：药水品种由上层按奖励来源确定。
 ***************************************************************************/
bool AdventureRun::OfferPotion(PlayerId player, PotionId id) {
  return !statistics_.abandoned && !session_ && !won_ &&
         resources_.OfferPotion(player, id);
}

/***************************************************************************
  函数名称：AdventureRun::ResolvePotion
  功    能：确认领取、替换或放弃待领药水。
  输入参数：player：玩家身份；take：是否领取奖励；replacement：用于替换的条目。
  返 回 值：处理成功时为 true，否则为 false。
  说    明：满栏时用替换下标定位原药水。
 ***************************************************************************/
bool AdventureRun::ResolvePotion(PlayerId player, bool take,
                                 std::optional<std::size_t> replacement) {
  return !statistics_.abandoned && (!session_ || InVictoryRewardPhase()) &&
         resources_.ResolvePotion(player, take, replacement);
}

/***************************************************************************
  函数名称：AdventureRun::OpenRelics
  功    能：展示指定玩家可选的遗物。
  输入参数：player：玩家身份。
  返 回 值：当前房间的遗物候选，无法开放时为空。
  说    明：检查商店、已打开宝箱或精英战后奖励条件。
 ***************************************************************************/
std::optional<RelicOffer> AdventureRun::OpenRelics(PlayerId player) {
  if (statistics_.abandoned) return std::nullopt;
  const auto node = rooms_.Rooms().Current();
  if (!node) return std::nullopt;
  const bool reward_phase = InVictoryRewardPhase();
  const auto room = *rooms_.Rooms().Visited(*node);
  const bool elite_cleared = !session_ && battleCleared_ &&
                             room.type == RoomType::Elite &&
                             resources_.Players().size() == 1;
  if ((session_ && !reward_phase) ||
      (!reward_phase && !elite_cleared && !resources_.Ready()))
    return std::nullopt;
  RelicRoom source;
  if (room.type == RoomType::Elite && (battleCleared_ || reward_phase))
    source = RelicRoom::Elite;
  else if (room.type == RoomType::Chest)
    source = RelicRoom::Chest;
  else if (room.type == RoomType::Shop)
    source = RelicRoom::Shop;
  else
    return std::nullopt;
  const auto* offer = resources_.OpenRelics(rooms_, player, source);
  if (!offer) return std::nullopt;
  return *offer;
}

/***************************************************************************
  函数名称：AdventureRun::ChooseRelic
  功    能：确认或放弃当前房间的遗物选择。
  输入参数：player：玩家身份；stage：当前章节；node：当前章节的房间编号；slot：目标槽位的索引；
            copyTarget：复制操作选择的目标牌下标。
  返 回 值：处理成功时为 true，否则为 false。
  说    明：核对展示时的章节和节点，空槽位表示放弃剩余奖励。
 ***************************************************************************/
bool AdventureRun::ChooseRelic(PlayerId player, int stage, MapNodeId node,
                               std::optional<std::size_t> slot,
                               std::optional<std::size_t> copyTarget) {
  if (statistics_.abandoned) return false;
  const bool reward_phase = InVictoryRewardPhase();
  bool elite_cleared = false;
  if (!session_ && battleCleared_ && rooms_.Rooms().Current() &&
      resources_.Players().size() == 1) {
    const auto room = rooms_.Rooms().Visited(*rooms_.Rooms().Current());
    elite_cleared = room && room->type == RoomType::Elite;
  }
  if ((session_ && !reward_phase) ||
      (!reward_phase && !elite_cleared && !resources_.Ready()) ||
      rooms_.Rooms().Map().stage != stage || rooms_.Rooms().Current() != node)
    return false;
  return resources_.ChooseRelic(player, {stage, node}, slot, copyTarget);
}

/***************************************************************************
  函数名称：AdventureRun::RemovalPrice
  功    能：查询当前商店的删牌费用。
  输入参数：player：玩家身份。
  返 回 值：本次费用，不能使用服务时为空。
  说    明：按该玩家的成功交易次数计算，同一家商店只能使用一次。
 ***************************************************************************/
std::optional<int> AdventureRun::RemovalPrice(PlayerId player) const {
  const auto& rooms = rooms_.Rooms();
  const auto node = rooms.Current();
  const auto* assets = resources_.Assets(player);
  if (statistics_.abandoned || session_ || !resources_.Ready() || !node ||
      !assets || rooms.Visited(*node)->type != RoomType::Shop ||
      assets->removalShops.count({rooms.Map().stage, *node}))
    return std::nullopt;
  const auto card =
      assets->relics.count(ancient::C05) ? ancient::C05 : RelicDefinitionId{};
  const auto price =
      AncientRemovalPrice(card, static_cast<int>(assets->removalShops.size()));
  if (!price) return std::nullopt;
  return ShopPrice(*price, assets->relics.count(ShopRelic(9)) != 0);
}

/***************************************************************************
  函数名称：AdventureRun::RemoveAtShop
  功    能：使用当前商店的删牌服务。
  输入参数：player：玩家身份；stage：当前章节；node：当前章节的房间编号；deckIndex：永久牌组中的下标。
  返 回 值：移除成功时为 true，否则为 false。
  说    明：按玩家和房间核对服务资格，使用永久牌组下标。
 ***************************************************************************/
bool AdventureRun::RemoveAtShop(PlayerId player, int stage, MapNodeId node,
                                std::size_t deckIndex) {
  const auto price = RemovalPrice(player);
  if (!price || rooms_.Rooms().Map().stage != stage ||
      rooms_.Rooms().Current() != node)
    return false;
  auto& p = *resources_.Find(player);
  if (deckIndex >= p.deck.size() || !CanRemoveEventCard(p.deck[deckIndex]) ||
      p.gold < *price)
    return false;
  auto& assets = resources_.assets_.at(player);
  assets.removalShops.emplace(stage, node);
  assets.spentInShop = true;
  p.gold -= *price;
  p.deck.erase(p.deck.begin() + deckIndex);
  p.canAddCard = true;
  return true;
}

/***************************************************************************
  函数名称：AdventureRun::StartBattle
  功    能：为当前房间装配并启动战斗。
  输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子。
  返 回 值：配置错误或开场更新。
  说    明：按场次编号区分不同尝试，战斗种子用于复现随机序列。
 ***************************************************************************/
BattleStartResult AdventureRun::StartBattle(BattleId id, std::uint64_t seed) {
  startedSetup_.reset();
  const auto& rooms = rooms_.Rooms();
  if (statistics_.abandoned || session_ || won_ || usedBattles_.count(id) ||
      !resources_.Ready() || (retrySeed_ && *retrySeed_ != seed)) {
    return {SetupError::InvalidParticipants, {}};
  }
  if (!rooms.Current() || battleCleared_)
    return {SetupError::InvalidEncounter, {}};
  const auto room = *rooms.Visited(*rooms.Current());
  const bool dragon = room.type == RoomType::Dragon && rooms.Map().stage == 4;
  const bool boss = room.type == RoomType::Boss && rooms.Map().boss.has_value();
  if ((mode_ == AdventureMode::BattleTest && !dragon && !boss &&
       !room.encounter) ||
      (!dragon && room.type != RoomType::Event && !room.encounter && !boss)) {
    return {SetupError::InvalidEncounter, {}};
  }

  std::vector<PlayerSetup> players;
  for (const auto& p : resources_.Players()) {
    const auto& assets = *resources_.Assets(p.player);
    PlayerSetup seat{p.player, assets.character, p.hp, p.maxHp, p.deck, {},
                     p.gold};
    for (const auto potion : assets.potions.held())
      seat.potions.push_back(static_cast<PotionDefinitionId>(potion));
    seat.potionCapacity = static_cast<std::uint32_t>(assets.potions.capacity());
    seat.canGainPotion = assets.potions.canGainPotion;
    seat.sacredBark = assets.relics.count(GeneralBossRelicId(17));
    seat.lizardTail =
        assets.relics.count(RareRelic(9)) && !assets.lizardTailSpent;
    // 遗物所有权不等于战斗触发器；未注册的局外遗物不能塞给 GameState。
    for (const auto relic : assets.acquisitionOrder) {
      if (relic == GeneralBossRelicId(18) && room.type != RoomType::Elite &&
          !boss && !dragon)
        continue;
      if (BattleContent().findRelic(relic)) seat.relics.push_back(relic);
    }
    // 预检首领的三个实际候选池，不提前登记已见，也不消耗正式奖励的随机数。
    if (boss && mode_ != AdventureMode::BattleTest) {
      auto preview = assets;
      if (!IssueBossOffer(p, preview, *rooms.Map().boss))
        return {SetupError::InvalidContent, {}};
    }
    auto prepared = PreparePlayer(std::move(seat));
    if (!std::holds_alternative<PlayerSetup>(prepared))
      return {SetupError::InvalidContent, {}};
    auto& entry =
        players.emplace_back(std::get<PlayerSetup>(std::move(prepared)));
    // 只在本次入场副本附加临时效果，不消耗检查点中的收益或写入永久遗物。
    AppendCardBenefits(entry.relics, assets.nextBattleEnergy,
                       assets.nextBattleDraw);
    for (const auto& benefit : assets.pending) {
      if (benefit.request != EventRequest::NextBattle &&
          benefit.request != EventRequest::DragonPreparation)
        continue;
      if (const auto relic =
              EventBenefitRelic(benefit.event, benefit.option, dragon)) {
        entry.relics.push_back(*relic);
      }
    }
  }
  auto checkpoint = Checkpoint();
  session_.emplace(std::move(players), core_, id, room.type,
                   enemyHitsAllPlayers_);
  auto& content = session_->content;
  auto result =
      dragon ? content.Start(id, seed, DragonEncounter{}, &startedSetup_)
      : room.type == RoomType::Event
          ? content.StartEvent(rooms_, id, seed, &startedSetup_)
      : room.encounter
          ? content.Start(id, seed, *room.encounter, &startedSetup_)
          : content.Start(id, seed, *rooms.Map().boss, &startedSetup_);
  if (result.error || result.update.stopped || !result.update.frame) {
    session_.reset();
  } else {
    usedBattles_.insert(id);
    retrySeed_ = seed;
    if (checkpoint) {
      checkpoint->retrySeed = seed;
      checkpoint->usedBattles.insert(id);
      entrance_ = std::move(checkpoint);
    }
    auto& attempt = session_->statistics.emplace();
    attempt.fight.id = id;
    attempt.fight.stage = rooms.Map().stage;
    attempt.fight.floor = rooms.Map().nodes[*rooms.Current()].floor;
    attempt.fight.room = room.type;
    attempt.fight.seats.resize(statistics_.seats.size());
    attempt.cards.resize(statistics_.seats.size());
    RecordBattleUpdate(result.update);
    if (replayCapture_ && startedSetup_ && mode_ == AdventureMode::Campaign &&
        !statistics_.assisted) {
      replayActive_ = true;
      replayCapture_->Begin(statistics_.id, attempt.fight, *startedSetup_);
      replayCapture_->Observe(*result.update.frame, nullptr);
    }
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureRun::Submit
  功    能：将席位命令交给当前战斗核心。
  输入参数：player：玩家身份；command：待提交的战斗操作。
  返 回 值：命令回执和可能产生的状态更新。
  说    明：使用房主确认的身份，战斗更新同时用于统计和录制。
 ***************************************************************************/
BattleUpdate AdventureRun::Submit(PlayerId player,
                                  const CommandEnvelope& command) try {
  if (statistics_.abandoned) return {};
  auto update = core_.submit(player, command);
  RecordBattleUpdate(update);
  if (replayActive_ && update.frame) {
    // 输入回应也可能更新原命令回执。只记录自身回执确认的命令，跳过仅返回回执的重试。
    const auto& stamp = update.frame->snapshot.stamp;
    const auto accepted =
        session_ && stamp.battle == session_->id &&
        stamp.battle == command.observed.battle &&
        std::any_of(update.results.begin(), update.results.end(),
                    [&](const auto& receipt) {
                      return receipt.key.battle == stamp.battle &&
                             receipt.key.player == player &&
                             receipt.key.id == command.id &&
                             (receipt.state == CommandState::Resolved ||
                              receipt.state == CommandState::WaitingForInput);
                    });
    if (accepted)
      replayCapture_->Observe(*update.frame, &command);
    else
      AbortReplay();  // 权威帧来源不明时跳过录像索引。
  }
  return update;
} catch (...) {
  AbortReplay();
  throw;
}

/***************************************************************************
  函数名称：AdventureRun::RecordBattleUpdate
  功    能：将战斗更新计入本局记录。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：按事件序号跟踪本次尝试的进度。
 ***************************************************************************/
void AdventureRun::RecordBattleUpdate(const BattleUpdate& update) {
  if (update.stopped) {
    AbortReplay();
    if (session_) session_->statistics.reset();
    return;
  }
  if (!session_ || !session_->statistics) return;
  if (!update.frame || update.frame->snapshot.stamp.battle != session_->id)
    return;
  auto& attempt = *session_->statistics;
  auto& fight = attempt.fight;
  const auto& frame = *update.frame;
  fight.rounds = std::max(fight.rounds, frame.snapshot.stamp.round);
  const auto seatForPlayer =
      [&](PlayerId player) -> std::optional<std::size_t> {
    for (std::size_t i = 0; i < statistics_.seats.size(); ++i) {
      if (statistics_.seats[i].player == player) return i;
    }
    return std::nullopt;
  };
  const auto seatForEntity =
      [&](EntityId entity) -> std::optional<std::size_t> {
    for (const auto& player : frame.snapshot.players) {
      if (player.combatant.id == entity) return seatForPlayer(player.player);
    }
    return std::nullopt;
  };
  // 权威端在每场战斗内按递增序号发布事件。
  for (const auto& event : frame.events) {
    if (event.battle != fight.id || event.sequence <= attempt.lastEvent)
      continue;
    attempt.lastEvent = event.sequence;
    if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data)) {
      const auto hpLost =
          static_cast<std::uint64_t>(std::max(0, damage->hpLost));
      const auto absorbed =
          static_cast<std::uint64_t>(std::max(0, damage->blockAbsorbed));
      if (const auto target = seatForEntity(damage->target)) {
        fight.seats[*target].taken += hpLost;
        fight.seats[*target].block += absorbed;
      } else if (std::any_of(frame.snapshot.enemies.begin(),
                             frame.snapshot.enemies.end(),
                             [&](const auto& enemy) {
                               return enemy.combatant.id == damage->target;
                             })) {
        const auto source =
            damage->source ? seatForEntity(*damage->source) : std::nullopt;
        if (source) {
          fight.seats[*source].damage += hpLost;
          fight.seats[*source].enemyBlock += absorbed;
        } else {
          // 核心不为中毒结算指定玩家来源。
          fight.unattributed += hpLost;
        }
      }
    } else if (const auto* aid =
                   std::get_if<AllyAttackAssistEvent>(&event.data)) {
      if (const auto seat = seatForPlayer(aid->player)) {
        fight.seats[*seat].allyPrevented +=
            static_cast<std::uint64_t>(std::max(0, aid->prevented));
        fight.seats[*seat].allyBonus +=
            static_cast<std::uint64_t>(std::max(0, aid->bonus));
      }
    } else if (const auto* played = std::get_if<CardPlayedEvent>(&event.data)) {
      if (const auto seat = seatForPlayer(played->player)) {
        ++fight.seats[*seat].plays;
        AddCardUsage(attempt.cards[*seat],
                     {played->card.definition, played->card.upgraded}, 1);
      }
    } else if (const auto* healed = std::get_if<HpHealedEvent>(&event.data)) {
      if (const auto seat = seatForPlayer(healed->player)) {
        fight.seats[*seat].healing +=
            static_cast<std::uint64_t>(std::max(0, healed->amount));
      }
    } else if (const auto* down = std::get_if<PlayerDiedEvent>(&event.data)) {
      if (const auto seat = seatForPlayer(down->player))
        ++fight.seats[*seat].downs;
    } else if (const auto* ended = std::get_if<BattleEndedEvent>(&event.data)) {
      fight.outcome = ended->outcome;
    }
  }
}

/***************************************************************************
  函数名称：AdventureRun::Cancel
  功    能：释放指定战斗的冒险会话，并转发核心真实停止更新。
  输入参数：id：本次战斗的场次编号；update：本次处理产生的战斗更新。
  返 回 值：满足条件时为 true，否则为 false。
  说    明：不写回战斗中的永久资源；既有调用省略输出参数即可。
 ***************************************************************************/
bool AdventureRun::Cancel(BattleId id, BattleUpdate* update) {
  if (!session_ || session_->finished || session_->id != id) return false;
  const bool canceled = session_->type == RoomType::Event
                            ? session_->content.CancelEvent(rooms_, id, update)
                            : session_->content.Cancel(id, update);
  if (canceled) {
    AbortReplay();
    session_.reset();
    entrance_.reset();
    startedSetup_.reset();
  }
  return canceled;
}

/***************************************************************************
  函数名称：AdventureRun::Finish
  功    能：将已结束的战斗交回冒险流程。
  输入参数：无。
  返 回 值：终局结算记录，无法结算时为空。
  说    明：战斗资源在终局确认后写回，选牌奖励另行处理。
 ***************************************************************************/
std::optional<BattleSettlement> AdventureRun::Finish() try {
  if (mode_ == AdventureMode::BattleTest || !session_ || session_->finished)
    return std::nullopt;
  auto result = session_->content.Finish();
  if (!result) return std::nullopt;
  session_->finished = true;
  retrySeed_.reset();
  entrance_.reset();
  const bool victory = result->outcome == BattleOutcome::Victory;
  const bool dragon = session_->type == RoomType::Dragon;
  won_ = victory && dragon;
  const bool specified =
      session_->type == RoomType::Event &&
      rooms_.Rooms().Visited(*rooms_.Rooms().Current())->outcome ==
          QuestionOutcome::SpecifiedBattle;
  const auto players = session_->game.players();
  const auto final = core_.snapshot();
  for (const auto& seat : players) {
    auto& p = *resources_.Find(seat.player);
    auto& assets = resources_.assets_.at(seat.player);
    const auto view =
        std::find_if(final.players.begin(), final.players.end(),
                     [&](const auto& v) { return v.player == seat.player; });
    if (view == final.players.end() ||
        !assets.potions.ReplaceBattleContents(view->potions))
      throw std::logic_error("战斗库存和冒险库存不匹配");
    assets.lizardTailSpent |= core_.spentLizardTail(seat.player);
    // 逃走的金币才成为永久净损失；已归还或仍在托管的不扣。先扣款，后计算正常战利品。
    p.gold -= core_.escapedGold(session_->id, p.player);
    // 仅在核心接受终局后替换上一战收益；未斩杀时自然清零，取消或重试不走这里。
    const auto reward = core_.killReward(seat.player);
    assets.nextBattleEnergy = reward.nextEnergy;
    assets.nextBattleDraw = reward.nextDraw;
    p.hp = seat.hp;
    p.maxHp =
        seat.maxHp +
        std::min(reward.maxHp, std::numeric_limits<int>::max() - seat.maxHp);
    ConsumeBenefits(p, dragon, victory);
    if (!victory) continue;
    const auto& relics = assets.relics;
    if (relics.count(UncommonRelic(6)) && p.hp <= p.maxHp / 2) {
      p.hp += std::min(12, p.maxHp - p.hp);
    }
    const auto heal = result->burningBloodHealing.find(p.player);
    if (heal != result->burningBloodHealing.end())
      p.hp += std::min(p.maxHp - p.hp, heal->second);
    if (dragon || specified) continue;
    if (session_->type == RoomType::Boss) {
      p.hp = p.maxHp;
      const int gold = 50 + (relics.count(CommonRelic(28)) ? 15 : 0);
      if (p.canGainGold)
        p.gold += std::min(gold, std::numeric_limits<int>::max() - p.gold);
    } else {
      PayCombatLoot(p, session_->type);
      if (session_->type == RoomType::Elite) {
        ++p.eliteWins;
        resources_.OpenRelics(rooms_, p.player, RelicRoom::Elite);
      }
    }
    if (session_->content.PendingCardRewardGroup(p.player))
      session_->awaitingCards.insert(p.player);
  }
  auto attempt = std::move(session_->statistics);
  session_->statistics.reset();
  if (session_->awaitingCards.empty()) CompleteBattle();
  if (attempt) {
    const bool observedTerminal = attempt->fight.outcome == result->outcome;
    attempt->fight.outcome = result->outcome;
    attempt->AddTo(statistics_);
    auto& fight = statistics_.fights.emplace_back(std::move(attempt->fight));
    if (replayActive_ && observedTerminal) {
      replayActive_ = false;
      fight.replayAttempt = replayCapture_->Complete(result->outcome);
    }
  }
  AbortReplay();
  if (!victory || dragon) statistics_.outcome = result->outcome;
  return result;
} catch (...) {
  AbortReplay();
  throw;
}

/***************************************************************************
  函数名称：AdventureRun::CompleteBattle
  功    能：收尾已完成的战斗会话。
  输入参数：无。
  返 回 值：无。
  说    明：释放当前会话并清除入场配置。
 ***************************************************************************/
void AdventureRun::CompleteBattle() {
  if (session_->type == RoomType::Event) {
    if (!session_->content.CloseEvent(rooms_))
      throw std::logic_error("事件与战斗终局不匹配");
  } else {
    battleCleared_ = core_.snapshot().outcome == BattleOutcome::Victory;
  }
  session_.reset();
  startedSetup_.reset();
}

/***************************************************************************
  函数名称：AdventureRun::InVictoryRewardPhase
  功    能：判断是否处在单人战后的奖励阶段。
  输入参数：无。
  返 回 值：非事件战斗已经胜利且会话已结算时为 true。
  说    明：允许未完成选牌时处理其他战利品。
 ***************************************************************************/
bool AdventureRun::InVictoryRewardPhase() const {
  return session_ && session_->finished && session_->type != RoomType::Event &&
         resources_.Players().size() == 1 &&
         core_.snapshot().outcome == BattleOutcome::Victory;
}

/***************************************************************************
  函数名称：AdventureRun::PendingCardRewardGroup
  功    能：查询指定玩家待处理的选牌组。
  输入参数：player：玩家身份。
  返 回 值：当前奖励组号，无待领奖励时为空。
  说    明：只查询本场仍待选牌的玩家。
 ***************************************************************************/
std::optional<std::size_t> AdventureRun::PendingCardRewardGroup(
    PlayerId player) const {
  if (!session_ || !session_->awaitingCards.count(player)) return std::nullopt;
  return session_->content.PendingCardRewardGroup(player);
}

/***************************************************************************
  函数名称：AdventureRun::OpenCards
  功    能：获取战后选牌候选。
  输入参数：id：本次战斗的场次编号；player：玩家身份；random：用于候选抽取的随机源；
            options：本次操作的可选设置。
  返 回 值：可领取的选牌组，场次或领取条件不满足时为空。
  说    明：使用第 0 组的奖励入口。
 ***************************************************************************/
std::optional<AdventureCardOffer> AdventureRun::OpenCards(
    BattleId id, PlayerId player, DecisionRandom& random,
    RewardOptions options) {
  return OpenCards(id, player, 0, random, options);
}

/***************************************************************************
  函数名称：AdventureRun::OpenCards
  功    能：获取战后选牌候选。
  输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；random：用于候选抽取的随机源；
            options：本次操作的可选设置。
  返 回 值：可领取的选牌组，场次或领取条件不满足时为空。
  说    明：先核对场次和待处理组号，再按席位处理奖励。
 ***************************************************************************/
std::optional<AdventureCardOffer> AdventureRun::OpenCards(
    BattleId id, PlayerId player, std::size_t group, DecisionRandom& random,
    RewardOptions options) {
  if (!session_ || session_->id != id ||
      PendingCardRewardGroup(player) != group)
    return std::nullopt;
  const auto& assets = resources_.assets_.at(player);
  options.bossHistory = &assets.bosses;
  options.questionCard = assets.relics.count(UncommonRelic(12)) != 0;
  options.brokenCrown = assets.relics.count(GeneralBossRelicId(1)) != 0;
  if (group == 0 && session_->type != RoomType::Boss &&
      assets.upgradeNextReward)
    options.upgraded = true;
  const auto* offer =
      session_->content.OpenCards(id, player, group, random, options);
  return offer ? std::optional<AdventureCardOffer>{*offer} : std::nullopt;
}

/***************************************************************************
  函数名称：AdventureRun::ChooseCard
  功    能：确认或跳过一组选牌奖励。
  输入参数：id：本次战斗的场次编号；player：玩家身份；selected：已选中的条目。
  返 回 值：本组处理成功时为 true，否则为 false。
  说    明：使用第 0 组的奖励入口。
 ***************************************************************************/
bool AdventureRun::ChooseCard(BattleId id, PlayerId player,
                              std::optional<std::size_t> selected) {
  return ChooseCard(id, player, 0, selected);
}

/***************************************************************************
  函数名称：AdventureRun::ChooseCard
  功    能：确认或跳过一组选牌奖励。
  输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；selected：已选中的条目。
  返 回 值：本组处理成功时为 true，否则为 false。
  说    明：先核对场次和待处理组号，再按席位处理奖励。
 ***************************************************************************/
bool AdventureRun::ChooseCard(BattleId id, PlayerId player, std::size_t group,
                              std::optional<std::size_t> selected) {
  if (!session_ || session_->id != id ||
      PendingCardRewardGroup(player) != group)
    return false;
  auto& p = *resources_.Find(player);
  auto& assets = resources_.assets_.at(player);
  // 镜中人目前唯一可兑现的专属遗物是印章。不能在选牌时耗尽最后一个复制名额。
  if (selected && session_->type == RoomType::Boss &&
      rooms_.Rooms().Map().boss == StageBoss::Mirror && p.deck.size() >= 4095)
    return false;
  if (!session_->content.ChooseCard(id, player, group, selected)) return false;
  if (selected) {
    for (const auto& seat : session_->game.players()) {
      if (seat.player != player) continue;
      // 仅带出本次新牌；不能覆盖前组已被遗物升级的副本或局外恢复。
      p.deck.push_back(seat.permanentDeck.back());
      AdventureResources::OnCardAdded(p, assets, p.deck.back());
      break;
    }
  }
  if (group == 0 && session_->type != RoomType::Boss) {
    if (assets.relics.count(ancient::C06)) assets.upgradeNextReward = !selected;
    if (!selected && assets.relics.count(BossRelicId(StageBoss::Taotie, 2))) {
      p.maxHp += std::min(3, std::numeric_limits<int>::max() - p.maxHp);
    }
  }
  p.canAddCard = p.deck.size() < 4096;
  if (!PendingCardRewardGroup(player)) session_->awaitingCards.erase(player);
  if (session_->awaitingCards.empty()) CompleteBattle();
  return true;
}
}  // namespace cts::content
