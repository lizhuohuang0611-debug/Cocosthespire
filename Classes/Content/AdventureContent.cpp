/***************************************************************************
  文件名称：AdventureContent.cpp
  功    能：实现装配冒险遭遇并将战斗结果交回房间流程。
  调用关系：BossTestConfig、AdventureRun、AdventureContentTests 引用本文件的实现，
            主要使用 CardRewards、Dragon 中的声明。
  说    明：对应 AdventureContent.h 的接口，文件内辅助逻辑服务于装配冒险遭遇并将战斗结果交回房间流程。
 ***************************************************************************/
#include "Content/AdventureContent.h"

#include <algorithm>
#include <utility>

#include "Content/CardRewards.h"
#include "Content/Dragon.h"

namespace cts::content {
using namespace cts::battle;
namespace {
/***************************************************************************
  函数名称：StageScaling
  功    能：取得章节缩放。
  输入参数：stage：当前章节；boss：是否当前首领，默认为 false。
  返 回 值：敌人缩放档位，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<EnemyScalingProfile> StageScaling(int stage, bool boss = false) {
  switch (stage) {
    case 1:
      return EnemyScalingProfile::Stage1;
    case 2:
      return EnemyScalingProfile::Stage2;
    case 3:
      return boss ? EnemyScalingProfile::Stage3Boss
                  : EnemyScalingProfile::Stage3Mobs;
    default:
      return std::nullopt;
  }
}
}  // namespace

/***************************************************************************
  函数名称：AdventureContent::PendingCardRewardGroup
  功    能：取得待处理牌奖励分组。
  输入参数：player：玩家身份。
  返 回 值：数量，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<std::size_t> AdventureContent::PendingCardRewardGroup(
    PlayerId player) const {
  const auto seat = rewards_.find(player);
  if (seat == rewards_.end()) return std::nullopt;
  const auto& groups = seat->second.groups;
  for (std::size_t group = 0; group < groups.size(); ++group) {
    if (!groups[group].offer || !groups[group].offer->resolved) return group;
  }
  return std::nullopt;
}

/***************************************************************************
  函数名称：AdventureContent::RewardsComplete
  功    能：奖励完成。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：由 AdventureContent 提供，使用当前实例的状态。
 ***************************************************************************/
bool AdventureContent::RewardsComplete() const {
  return std::none_of(rewards_.begin(), rewards_.end(),
                      [this](const auto& entry) {
                        return PendingCardRewardGroup(entry.first).has_value();
                      });
}

/***************************************************************************
  函数名称：AdventureContent::Start
  功    能：根据遭遇类型装配并启动战斗。
  输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子；encounter：遭遇配置；
            started：用于接收实际开场配置的可选输出指针。
  返 回 值：配置错误或开场更新。
  说    明：根据参战人数选择敌人定义，按需通过 started 返回实际配置。
 ***************************************************************************/
BattleStartResult AdventureContent::Start(BattleId id, std::uint64_t seed,
                                          BattleEncounter encounter,
                                          std::optional<BattleSetup>* started) {
  if (started) started->reset();
  const auto count = game_.players().size();
  if (std::holds_alternative<DragonEncounter>(encounter)) {
    const auto* def = DragonDefinition(count);
    if (!def) return {SetupError::InvalidEncounter, {}};
    auto result = StartLineup(id, seed, {def->id}, std::nullopt,
                              EnemyScalingProfile::Dragon, started);
    if (result.update.frame && !result.error && !result.update.stopped)
      finalBattle_ = true;
    return result;
  }
  if (const auto* boss = std::get_if<StageBoss>(&encounter)) {
    const auto lineup = BossLineup(*boss, count);
    if (lineup.empty()) return {SetupError::InvalidEncounter, {}};
    const auto& bosses = StageBosses();
    const auto info =
        std::find_if(bosses.begin(), bosses.end(),
                     [&](const auto& entry) { return entry.boss == *boss; });
    const auto scaling =
        info == bosses.end() ? std::nullopt : StageScaling(info->stage, true);
    if (!scaling) return {SetupError::InvalidEncounter, {}};
    return StartLineup(id, seed, lineup, *boss, *scaling, started);
  }
  const auto& encounterGroup = std::get<EncounterGroup>(encounter);
  const auto group = ResolveEncounter(encounterGroup, count);
  const auto scaling = StageScaling(encounterGroup.stage);
  if (!group || !scaling) return {SetupError::InvalidEncounter, {}};
  return StartLineup(id, seed, *group, std::nullopt, *scaling, started);
}

/***************************************************************************
  函数名称：AdventureContent::StartEvent
  功    能：根据事件房间的状态启动战斗。
  输入参数：events：当前事件房间的流程状态；id：本次战斗的场次编号；seed：用于复现随机序列的种子；
            started：用于接收实际开场配置的可选输出指针。
  返 回 值：配置错误或开场更新。
  说    明：先核对事件席位与当前玩家，按事件规则选择遭遇。
 ***************************************************************************/
BattleStartResult AdventureContent::StartEvent(
    EventRun& events, BattleId id, std::uint64_t seed,
    std::optional<BattleSetup>* started) {
  if (started) started->reset();
  const auto players = game_.players();
  if (events.Seats().size() != players.size())
    return {SetupError::InvalidParticipants, {}};
  for (std::size_t i = 0; i < players.size(); ++i) {
    if (events.Seats()[i] != players[i].player)
      return {SetupError::InvalidParticipants, {}};
  }
  // 先在副本抽组。只有真实首帧成功，才消耗保护次数并重置问号战斗率。
  auto pending = events;
  const auto fight = pending.BeginBattle(id);
  if (!fight) return {SetupError::InvalidEncounter, {}};
  const auto scaling = StageScaling(
      fight->normal ? fight->normal->stage : pending.Rooms().Map().stage);
  if (!scaling) return {SetupError::InvalidEncounter, {}};
  EnemyLineup lineup;
  if (fight->normal) {
    const auto group = ResolveEncounter(*fight->normal, players.size());
    if (!group) return {SetupError::InvalidEncounter, {}};
    lineup = *group;
  } else {
    for (const auto code : fight->monsters) {
      const auto* monster = FindMonster(code);
      if (!monster) return {SetupError::InvalidEncounter, {}};
      lineup.push_back(players.size() == 2 ? monster->duo.id
                                           : monster->solo.id);
    }
  }
  auto result = StartLineup(id, seed, lineup, std::nullopt, *scaling, started);
  if (!result.error && !result.update.stopped && result.update.frame) {
    event_ = EventBinding{id, pending.Current()->id, !fight->normal};
    events = std::move(pending);
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureContent::StartLineup
  功    能：计算入场结果中的开始阵容。
  输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子；lineup：阵容；boss：当前首领；
            scaling：缩放；started：用于接收实际开场配置的可选输出指针。
  返 回 值：入场校验错误或开场更新。
  说    明：处理过程中调用 RewardsComplete、game_.players、FindCharacterInfo。
 ***************************************************************************/
BattleStartResult AdventureContent::StartLineup(
    BattleId id, std::uint64_t seed, const EnemyLineup& lineup,
    std::optional<StageBoss> boss, EnemyScalingProfile scaling,
    std::optional<BattleSetup>* started) {
  if (active_ || event_ || !RewardsComplete())
    return {SetupError::InvalidParticipants, {}};
  const auto players = game_.players();
  for (const auto& player : players) {
    const auto* hero = FindCharacterInfo(player.character);
    if (!hero || !hero->definition) return {SetupError::InvalidContent, {}};
    if (player.hp <= 0) return {SetupError::InvalidStats, {}};
  }
  auto setup = game_.beginBattle(id, seed, lineup, enemyHitsAllPlayers_);
  if (!setup) return {SetupError::InvalidParticipants, {}};
  setup->enemyScaling = scaling;
  auto result = core_.start(*setup);
  if (result.error || result.update.stopped || !result.update.frame) {
    game_.cancelBattle(id);
    return result;
  }
  active_ = id;
  victory_.reset();
  rewards_.clear();
  boss_ = boss;
  finalBattle_ = false;
  if (started) *started = std::move(setup);
  return result;
}

/***************************************************************************
  函数名称：AdventureContent::Matches
  功    能：匹配。
  输入参数：events：当前事件房间的流程状态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 events.Current。
 ***************************************************************************/
bool AdventureContent::Matches(const EventRun& events) const {
  const auto* room = events.Current();
  return event_ && room && room->id == event_->event &&
         room->battle == event_->battle && room->phase == EventPhase::Battle;
}

/***************************************************************************
  函数名称：AdventureContent::CloseEvent
  功    能：关闭事件。
  输入参数：events：当前事件房间的流程状态。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Matches、RewardsComplete、core_.snapshot。
 ***************************************************************************/
bool AdventureContent::CloseEvent(EventRun& events) {
  if (active_ || !Matches(events) || !RewardsComplete()) return false;
  const auto snapshot = core_.snapshot();
  if (snapshot.stamp.battle != event_->battle || !snapshot.outcome ||
      !events.EndBattle(event_->battle, *snapshot.outcome,
                        snapshot.stamp.round))
    return false;
  event_.reset();
  return true;
}

/***************************************************************************
  函数名称：AdventureContent::CancelEvent
  功    能：取消与事件房间关联的战斗。
  输入参数：events：当前事件房间的流程状态；id：本次战斗的场次编号；update：本次处理产生的战斗更新。
  返 回 值：取消成功时为 true，否则为 false。
  说    明：核对事件、场次及终局状态，按需写出停止更新。
 ***************************************************************************/
bool AdventureContent::CancelEvent(EventRun& events, BattleId id,
                                   BattleUpdate* update) {
  if (!Matches(events) || active_ != id || core_.snapshot().outcome)
    return false;
  auto stopped = core_.abort(id, BattleStopReason::RoomAborted);
  if (!game_.cancelBattle(id)) return false;
  active_.reset();
  event_.reset();
  if (!events.RetryBattle(id)) return false;
  if (update) *update = std::move(stopped);
  return true;
}

/***************************************************************************
  函数名称：AdventureContent::Cancel
  功    能：取消当前未结束的普通战斗。
  输入参数：id：本次战斗的场次编号；update：本次处理产生的战斗更新。
  返 回 值：取消成功时为 true，否则为 false。
  说    明：排除事件战斗和已有终局的场次，按需写出停止更新。
 ***************************************************************************/
bool AdventureContent::Cancel(BattleId id, BattleUpdate* update) {
  if (event_ || active_ != id || core_.snapshot().outcome) return false;
  auto stopped = core_.abort(id, BattleStopReason::RoomAborted);
  if (!game_.cancelBattle(id)) return false;
  active_.reset();
  if (update) *update = std::move(stopped);
  return true;
}

/***************************************************************************
  函数名称：AdventureContent::Finish
  功    能：读取终局并结算本场遭遇。
  输入参数：无。
  返 回 值：结算结果，没有匹配的终局时为空。
  说    明：先核对场次及胜负，再计算相应的席位收益。
 ***************************************************************************/
std::optional<BattleSettlement> AdventureContent::Finish() {
  if (!active_) return std::nullopt;
  const auto snapshot = core_.snapshot();
  if (snapshot.stamp.battle != *active_ || !snapshot.outcome)
    return std::nullopt;
  std::map<PlayerId, std::size_t> counts;
  std::map<PlayerId, SeatReward> rewards;
  if (snapshot.outcome == BattleOutcome::Victory && !finalBattle_ &&
      (!event_ || !event_->specified)) {
    for (const auto& seat : game_.players()) {
      const auto extra = core_.killReward(seat.player).extraCardGroups;
      const auto count = 1 + static_cast<std::size_t>(extra);
      counts.emplace(seat.player, count);
      rewards.emplace(seat.player,
                      SeatReward{FindCharacterInfo(seat.character)->pool,
                                 std::vector<RewardGroup>(count)});
    }
  }
  if (!game_.applyTerminal(snapshot, counts)) return std::nullopt;
  active_.reset();
  rewards_.swap(rewards);
  BattleSettlement result{*snapshot.outcome, {}};
  if (result.outcome == BattleOutcome::Victory) {
    victory_ = snapshot.stamp.battle;
    for (const auto& seat : game_.players()) {
      const auto& hero = *FindCharacterInfo(seat.character);
      if (hero.starterRelic == kBurningBlood) {
        result.burningBloodHealing.emplace(
            seat.player, BurningBloodHealing(seat.hp, seat.maxHp));
      }
    }
  }
  return result;
}

/***************************************************************************
  函数名称：AdventureContent::OpenCards
  功    能：计算冒险牌候选奖励中的打开卡牌。
  输入参数：id：本次战斗的场次编号；player：玩家身份；random：用于候选抽取的随机源；
            options：本次操作的可选设置。
  返 回 值：冒险牌候选奖励指针。
  说    明：处理过程中调用 OpenCards。
 ***************************************************************************/
const AdventureCardOffer* AdventureContent::OpenCards(BattleId id,
                                                      PlayerId player,
                                                      DecisionRandom& random,
                                                      RewardOptions options) {
  return OpenCards(id, player, 0, random, options);
}

/***************************************************************************
  函数名称：AdventureContent::OpenCards
  功    能：计算冒险牌候选奖励中的打开卡牌。
  输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；random：用于候选抽取的随机源；
            options：本次操作的可选设置。
  返 回 值：冒险牌候选奖励指针，未找到时返回 nullptr。
  说    明：处理过程中调用 reward.offer->HasShortfall、options.bossHistory->Preview、PlayableRewardCards。
 ***************************************************************************/
const AdventureCardOffer* AdventureContent::OpenCards(BattleId id,
                                                      PlayerId player,
                                                      std::size_t group,
                                                      DecisionRandom& random,
                                                      RewardOptions options) {
  const auto it = rewards_.find(player);
  if (victory_ != id || it == rewards_.end() ||
      group >= it->second.groups.size())
    return nullptr;
  auto& reward = it->second.groups[group];
  if (reward.offer) {
    if (reward.offer->HasShortfall() && options.mode == RewardMode::RequireFull)
      return nullptr;
    return &*reward.offer;
  }

  AdventureCardOffer offer;
  if (boss_) {
    options.rarity = Rarity::Rare;
    options.upgraded = false;
    if (options.bossHistory) {
      const auto preview = options.bossHistory->Preview(*boss_);
      if (!preview) return nullptr;
      offer.required = preview->rareCardChoices;
    }
  }
  if (options.brokenCrown) offer.required = 1;
  if (options.questionCard) ++offer.required;
  if (options.rarity != Rarity::Common && options.rarity != Rarity::Uncommon &&
      options.rarity != Rarity::Rare)
    return nullptr;
  auto pool = PlayableRewardCards(it->second.pool, rewards_.size() == 2,
                                  options.rarity, options.upgraded);
  if (pool.size() < offer.required &&
      options.mode != RewardMode::AllowShortfallForTesting) {
    reward.shortfall = true;
    return nullptr;
  }
  // 联调可少发但不跨品质补牌；零候选仍保留可显式跳过的奖励记录。
  if (!pool.empty()) {
    const auto count = std::min(offer.required, pool.size());
    auto cards = SampleDistinct(std::move(pool), count, random);
    if (!cards) return nullptr;
    offer.choices = std::move(*cards);
  }
  reward.offer = std::move(offer);
  return &*reward.offer;
}

/***************************************************************************
  函数名称：AdventureContent::ChooseCard
  功    能：选择牌。
  输入参数：id：本次战斗的场次编号；player：玩家身份；index：目标索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ChooseCard。
 ***************************************************************************/
bool AdventureContent::ChooseCard(BattleId id, PlayerId player,
                                  std::optional<std::size_t> index) {
  return ChooseCard(id, player, 0, index);
}

/***************************************************************************
  函数名称：AdventureContent::ChooseCard
  功    能：选择牌。
  输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；index：目标索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 game_.chooseCardReward、reward.offer.emplace。
 ***************************************************************************/
bool AdventureContent::ChooseCard(BattleId id, PlayerId player,
                                  std::size_t group,
                                  std::optional<std::size_t> index) {
  const auto it = rewards_.find(player);
  if (victory_ != id || it == rewards_.end() ||
      group >= it->second.groups.size())
    return false;
  auto& reward = it->second.groups[group];
  if (!reward.offer) {
    // 只有已检查过的不足额奖励可主动跳过，禁止在未展示前直接领取或跳过。
    if (!reward.shortfall || index ||
        !game_.chooseCardReward(id, player, group, {}, std::nullopt))
      return false;
    reward.offer.emplace().resolved = true;
    return true;
  }
  auto& offer = *reward.offer;
  if (offer.resolved || (index && *index >= offer.choices.size())) return false;
  // 只有核心接受这次永久写回后，才可以锁定本地选项。失败不重新抽牌。
  if (!game_.chooseCardReward(id, player, group, offer.choices, index))
    return false;
  offer.selected = index;
  offer.resolved = true;
  return true;
}

}  // namespace cts::content
