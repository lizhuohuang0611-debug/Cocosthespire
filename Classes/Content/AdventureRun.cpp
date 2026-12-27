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

void AdventureRun::AttemptStatistics::AddTo(RunStatistics& run) const {
  run.unattributed += fight.unattributed;
  for (std::size_t i = 0; i < run.seats.size(); ++i) {
    auto& seat = run.seats[i];
    AddContribution(seat.totals, fight.seats[i]);
    for (const auto& usage : cards[i])
      AddCardUsage(seat.cards, usage.card, usage.plays);
  }
}

AdventureRun::Session::Session(std::vector<PlayerSetup> players,
                               BattleSystem& core, BattleId battle,
                               RoomType room, bool enemyHitsAllPlayers)
    : game(BattleContent(), std::move(players)),
      content(game, core, enemyHitsAllPlayers),
      id(battle),
      type(room) {}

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

AdventureRun::~AdventureRun() { AbortReplay(); }

void AdventureRun::SetReplayCapture(
    std::unique_ptr<ReplayCapture> capture) noexcept {
  AbortReplay();
  replayCapture_ = std::move(capture);
}

void AdventureRun::AbortReplay() noexcept {
  if (!replayActive_) return;
  replayActive_ = false;
  replayCapture_->Abort();
}

RunStatistics AdventureRun::StableStatistics() const {
  auto result = statistics_;
  for (std::size_t i = 0; i < result.seats.size(); ++i) {
    result.seats[i].deck = resources_.Players()[i].deck;
  }
  return result;
}

RunStatistics AdventureRun::Statistics() const {
  auto result = StableStatistics();
  if (session_ && session_->statistics) {
    const auto& attempt = *session_->statistics;
    attempt.AddTo(result);
    result.active = attempt.fight;
  }
  return result;
}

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

std::optional<AdventureCheckpoint> AdventureRun::Checkpoint() const {
  if (mode_ == AdventureMode::BattleTest || statistics_.abandoned)
    return std::nullopt;
  if (session_) return session_->finished ? std::nullopt : entrance_;
  return AdventureCheckpoint{seed_,    resources_,   rooms_,
                             balance_, usedBattles_, battleCleared_,
                             won_,     retrySeed_,   StableStatistics()};
}

std::vector<CardView> AdventureRun::PileCards(PlayerId player,
                                              CardZone zone) const {
  return core_.pileCards(player, zone);
}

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

battle::BattleUpdate AdventureRun::DebugWin(battle::BattleId id) {
  if (statistics_.abandoned || mode_ == AdventureMode::Tutorial || !session_ ||
      session_->id != id)
    return {};
  auto update = core_.debugWin(id);
  if (update.frame || update.stopped) MarkAssisted();
  RecordBattleUpdate(update);
  return update;
}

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

std::optional<RoomResult> AdventureRun::Enter(MapNodeId node) {
  return EnterRoom(node, std::nullopt);
}

std::optional<RoomResult> AdventureRun::EnterTutorialEvent(MapNodeId node,
                                                           EventId event) {
  if (mode_ != AdventureMode::Tutorial) return std::nullopt;
  return EnterRoom(node, event);
}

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

bool AdventureRun::Vote(PlayerId player, std::size_t option) {
  return !statistics_.abandoned && !session_ && resources_.Ready() &&
         rooms_.Choose(player, option, resources_.Players());
}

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

bool AdventureRun::ChooseEventCard(EventId event, PlayerId player,
                                   std::size_t group,
                                   std::optional<std::size_t> selected) {
  return !statistics_.abandoned && !session_ &&
         resources_.ChooseEventCard(event, player, group, selected);
}

bool AdventureRun::Camp(PlayerId player, CampAction action,
                        std::optional<std::size_t> target) {
  return !statistics_.abandoned && !session_ &&
         resources_.UseCampfire(rooms_, player, action, target);
}

bool AdventureRun::DiscardPotion(PlayerId player, std::size_t slot) {
  auto assets = resources_.assets_.find(player);
  return !statistics_.abandoned && !session_ && !won_ &&
         assets != resources_.assets_.end() &&
         assets->second.potions.Consume(slot);
}

bool AdventureRun::OfferPotion(PlayerId player, PotionId id) {
  return !statistics_.abandoned && !session_ && !won_ &&
         resources_.OfferPotion(player, id);
}

bool AdventureRun::ResolvePotion(PlayerId player, bool take,
                                 std::optional<std::size_t> replacement) {
  return !statistics_.abandoned && (!session_ || InVictoryRewardPhase()) &&
         resources_.ResolvePotion(player, take, replacement);
}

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
  输入参数：id、update（可选输出）。
  返 回 值：是否成功。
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

bool AdventureRun::InVictoryRewardPhase() const {
  return session_ && session_->finished && session_->type != RoomType::Event &&
         resources_.Players().size() == 1 &&
         core_.snapshot().outcome == BattleOutcome::Victory;
}

std::optional<std::size_t> AdventureRun::PendingCardRewardGroup(
    PlayerId player) const {
  if (!session_ || !session_->awaitingCards.count(player)) return std::nullopt;
  return session_->content.PendingCardRewardGroup(player);
}

std::optional<AdventureCardOffer> AdventureRun::OpenCards(
    BattleId id, PlayerId player, DecisionRandom& random,
    RewardOptions options) {
  return OpenCards(id, player, 0, random, options);
}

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

bool AdventureRun::ChooseCard(BattleId id, PlayerId player,
                              std::optional<std::size_t> selected) {
  return ChooseCard(id, player, 0, selected);
}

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
