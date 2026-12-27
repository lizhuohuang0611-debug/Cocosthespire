#include "Content/AdventureContent.h"

#include <algorithm>
#include <utility>

#include "Content/CardRewards.h"
#include "Content/Dragon.h"

namespace cts::content {
using namespace cts::battle;
namespace {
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

bool AdventureContent::RewardsComplete() const {
  return std::none_of(rewards_.begin(), rewards_.end(),
                      [this](const auto& entry) {
                        return PendingCardRewardGroup(entry.first).has_value();
                      });
}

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

bool AdventureContent::Matches(const EventRun& events) const {
  const auto* room = events.Current();
  return event_ && room && room->id == event_->event &&
         room->battle == event_->battle && room->phase == EventPhase::Battle;
}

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
  功    能：取消事件战并恢复事件的待开战状态。
  输入参数：events、id、update（可选停止更新输出）。
  返 回 值：是否成功。
  说    明：保留真实中断回执及清除选择的停止帧；不重复发奖励。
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
  功    能：取消普通战斗及局内临时 GameState。
  输入参数：id、update（可选停止更新输出）。
  返 回 值：是否成功。
  说    明：成功时返回真实 Core 停止更新；此前技术停止时可能为空。
 ***************************************************************************/
bool AdventureContent::Cancel(BattleId id, BattleUpdate* update) {
  if (event_ || active_ != id || core_.snapshot().outcome) return false;
  auto stopped = core_.abort(id, BattleStopReason::RoomAborted);
  if (!game_.cancelBattle(id)) return false;
  active_.reset();
  if (update) *update = std::move(stopped);
  return true;
}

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

const AdventureCardOffer* AdventureContent::OpenCards(BattleId id,
                                                      PlayerId player,
                                                      DecisionRandom& random,
                                                      RewardOptions options) {
  return OpenCards(id, player, 0, random, options);
}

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

bool AdventureContent::ChooseCard(BattleId id, PlayerId player,
                                  std::optional<std::size_t> index) {
  return ChooseCard(id, player, 0, index);
}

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
