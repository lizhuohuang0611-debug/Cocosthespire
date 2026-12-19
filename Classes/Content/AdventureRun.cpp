#include "Content/AdventureRun.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace cts::content {
using namespace cts::battle;

AdventureRun::Session::Session(std::vector<PlayerSetup> players, BattleSystem& core,
    BattleId battle, RoomType room)
    : game(BattleContent(), std::move(players)), content(game, core), id(battle), type(room) {}

AdventureRun::AdventureRun(const std::vector<AdventureSeat>& seats, StageMap map, std::uint64_t seed,
                           std::set<EventId> seen)
    : seed_(seed), resources_(seats, seed), rooms_(std::move(map), seed, std::move(seen)) {
  resources_.EnterMap(rooms_.Rooms().Map().stage);
}

bool AdventureRun::CanLeave() const {
  if (session_ || !resources_.Ready()) return false;
  const auto node = rooms_.Rooms().Current();
  if (!node) return true;
  const auto room = *rooms_.Rooms().Visited(*node);
  switch (room.type) {
    case RoomType::Event: return rooms_.Current() && rooms_.Current()->phase == EventPhase::Done;
    case RoomType::Monster: case RoomType::Elite: case RoomType::Boss: return battleCleared_;
    case RoomType::Dragon: return false;
    default: return true;
  }
}

std::optional<RoomResult> AdventureRun::Enter(MapNodeId node) {
  if (rooms_.Rooms().Current() == node) return rooms_.Rooms().Visited(node);
  if (!CanLeave()) return std::nullopt;
  auto next = rooms_;
  auto resources = resources_;
  const auto& map = rooms_.Rooms().Map();
  if (node >= map.nodes.size()) return std::nullopt;
  resources.RefreshEventRelics(map.stage, map.nodes[node].floor);
  const auto room = next.Enter(node, resources.Players());
  if (!room || (room->type == RoomType::Campfire && !resources.ArriveCampfire(next))) {
    return std::nullopt;
  }
  for (auto& p : resources.players_) {
    const auto& assets = resources.assets_.at(p.player);
    const auto& owned = assets.relics;
    if (!assets.spentInShop && p.canGainGold && owned.count(CommonRelic(36))) {
      p.gold += std::min(12, std::numeric_limits<int>::max() - p.gold);
    }
    if (map.nodes[node].type == RoomType::Event && owned.count(UncommonRelic(29))) {
      p.hp += std::min(5, p.maxHp - p.hp);
    }
    if (room->type == RoomType::Shop && owned.count(CommonRelic(18))) {
      p.hp += std::min(15, p.maxHp - p.hp);
    }
  }
  if (room->type == RoomType::Shop || room->type == RoomType::Chest) {
    const auto source = room->type == RoomType::Shop ? RelicRoom::Shop : RelicRoom::Chest;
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
  if (!CanLeave() || !current.Current() || !battleCleared_ || map.stage != current.Map().stage + 1 ||
      map.stage > 4 || map.nodes.empty() || current.Visited(*current.Current())->type != RoomType::Boss) {
    return false;
  }
  rooms_ = EventRun(std::move(map), seed_, rooms_.Seen());
  resources_.EnterMap(rooms_.Rooms().Map().stage);
  battleCleared_ = false;
  return true;
}

bool AdventureRun::Vote(PlayerId player, std::size_t option) {
  return !session_ && resources_.Ready() && rooms_.Choose(player, option, resources_.Players());
}

bool AdventureRun::SettleEvent(const EventTargets& targets, const EventRelicTargets& tradeIns) {
  return !session_ && resources_.SettleEvent(rooms_, targets, tradeIns);
}

bool AdventureRun::ChooseEventCard(EventId event, PlayerId player, std::size_t group,
                                   std::optional<std::size_t> selected) {
  return !session_ && resources_.ChooseEventCard(event, player, group, selected);
}

bool AdventureRun::Camp(PlayerId player, CampAction action, std::optional<std::size_t> target) {
  return !session_ && resources_.UseCampfire(rooms_, player, action, target);
}

bool AdventureRun::OfferPotion(PlayerId player, PotionId id) {
  return !session_ && resources_.OfferPotion(player, id);
}

bool AdventureRun::ResolvePotion(PlayerId player, bool take, std::optional<std::size_t> replacement) {
  return !session_ && resources_.ResolvePotion(player, take, replacement);
}

std::optional<RelicOffer> AdventureRun::OpenRelics(PlayerId player) {
  const auto node = rooms_.Rooms().Current();
  if (session_ || !resources_.Ready() || !node) return std::nullopt;
  const auto room = *rooms_.Rooms().Visited(*node);
  RelicRoom source;
  if (room.type == RoomType::Elite && battleCleared_) source = RelicRoom::Elite;
  else if (room.type == RoomType::Chest) source = RelicRoom::Chest;
  else if (room.type == RoomType::Shop) source = RelicRoom::Shop;
  else return std::nullopt;
  const auto* offer = resources_.OpenRelics(rooms_, player, source);
  if (!offer) return std::nullopt;
  return *offer;
}

bool AdventureRun::ChooseRelic(PlayerId player, int stage, MapNodeId node,
                               std::optional<std::size_t> slot, std::optional<std::size_t> copyTarget) {
  if (session_ || !resources_.Ready() || rooms_.Rooms().Map().stage != stage ||
      rooms_.Rooms().Current() != node) return false;
  return resources_.ChooseRelic(player, {stage, node}, slot, copyTarget);
}

std::optional<int> AdventureRun::RemovalPrice(PlayerId player) const {
  const auto& rooms = rooms_.Rooms();
  const auto node = rooms.Current();
  const auto* assets = resources_.Assets(player);
  if (session_ || !resources_.Ready() || !node || !assets ||
      rooms.Visited(*node)->type != RoomType::Shop ||
      assets->removalShops.count({rooms.Map().stage, *node})) return std::nullopt;
  const auto card = assets->relics.count(ancient::C05) ? ancient::C05 : RelicDefinitionId{};
  const auto price = AncientRemovalPrice(card, static_cast<int>(assets->removalShops.size()));
  if (!price) return std::nullopt;
  return ShopPrice(*price, assets->relics.count(ShopRelic(9)) != 0);
}

bool AdventureRun::RemoveAtShop(PlayerId player, int stage, MapNodeId node, std::size_t deckIndex) {
  const auto price = RemovalPrice(player);
  if (!price || rooms_.Rooms().Map().stage != stage || rooms_.Rooms().Current() != node) return false;
  auto& p = *resources_.Find(player);
  if (deckIndex >= p.deck.size() || !CanRemoveEventCard(p.deck[deckIndex]) || p.gold < *price) return false;
  auto& assets = resources_.assets_.at(player);
  assets.removalShops.emplace(stage, node);
  assets.spentInShop = true;
  p.gold -= *price;
  p.deck.erase(p.deck.begin() + deckIndex);
  p.canAddCard = true;
  return true;
}

BattleStartResult AdventureRun::StartBattle(BattleId id, std::uint64_t seed) {
  const auto& rooms = rooms_.Rooms();
  if (session_ || !resources_.Ready()) return {SetupError::InvalidParticipants, {}};
  if (!rooms.Current() || battleCleared_) return {SetupError::InvalidEncounter, {}};
  const auto room = *rooms.Visited(*rooms.Current());
  if (room.type != RoomType::Event && !room.encounter &&
      !(room.type == RoomType::Boss && rooms.Map().boss)) return {SetupError::InvalidEncounter, {}};

  std::vector<PlayerSetup> players;
  for (const auto& p : resources_.Players()) {
    const auto& assets = *resources_.Assets(p.player);
    PlayerSetup seat{p.player, assets.character, p.hp, p.maxHp, p.deck, {}};
    // 遗物所有权不等于战斗触发器；未注册的局外遗物不能塞给 GameState。
    for (const auto relic : assets.relics) {
      if (BattleContent().findRelic(relic)) seat.relics.push_back(relic);
    }
    auto prepared = PreparePlayer(std::move(seat));
    if (!std::holds_alternative<PlayerSetup>(prepared)) return {SetupError::InvalidContent, {}};
    players.push_back(std::get<PlayerSetup>(std::move(prepared)));
  }
  session_.emplace(std::move(players), core_, id, room.type);
  auto& content = session_->content;
  auto result = room.type == RoomType::Event ? content.StartEvent(rooms_, id, seed)
      : room.encounter ? content.Start(id, seed, *room.encounter)
                       : content.Start(id, seed, *rooms.Map().boss);
  if (result.error || result.update.stopped || !result.update.frame) session_.reset();
  return result;
}

BattleUpdate AdventureRun::Submit(PlayerId player, const CommandEnvelope& command) {
  return core_.submit(player, command);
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
  if (canceled) session_.reset();
  return canceled;
}

std::optional<BattleSettlement> AdventureRun::Finish() {
  if (!session_ || session_->finished) return std::nullopt;
  auto result = session_->content.Finish();
  if (!result) return std::nullopt;
  session_->finished = true;
  const bool victory = result->outcome == BattleOutcome::Victory;
  const bool specified = session_->type == RoomType::Event &&
      rooms_.Rooms().Visited(*rooms_.Rooms().Current())->outcome == QuestionOutcome::SpecifiedBattle;
  const auto players = session_->game.players();
  for (const auto& seat : players) {
    auto& p = *resources_.Find(seat.player);
    p.hp = seat.hp;
    p.maxHp = seat.maxHp;
    if (!victory) continue;
    const auto& relics = resources_.assets_.at(p.player).relics;
    if (relics.count(UncommonRelic(6)) && p.hp <= p.maxHp / 2) {
      p.hp += std::min(12, p.maxHp - p.hp);
    }
    const auto heal = result->burningBloodHealing.find(p.player);
    if (heal != result->burningBloodHealing.end()) p.hp += std::min(p.maxHp - p.hp, heal->second);
    if (session_->type == RoomType::Elite) {
      ++p.eliteWins;
      if (p.canGainGold && relics.count(ancient::C02)) {
        p.gold += std::min(50, std::numeric_limits<int>::max() - p.gold);
      }
      resources_.OpenRelics(rooms_, p.player, RelicRoom::Elite);
    }
    if (session_->type == RoomType::Boss) {
      p.hp = p.maxHp;
      if (p.canGainGold) p.gold += std::min(50, std::numeric_limits<int>::max() - p.gold);
    }
    if (!specified) session_->awaitingCards.insert(p.player);
  }
  if (session_->awaitingCards.empty()) CompleteBattle();
  return result;
}

void AdventureRun::CompleteBattle() {
  if (session_->type == RoomType::Event) {
    if (!session_->content.CloseEvent(rooms_)) throw std::logic_error("事件与战斗终局不匹配");
  } else {
    battleCleared_ = core_.snapshot().outcome == BattleOutcome::Victory;
  }
  session_.reset();
}

std::optional<AdventureCardOffer> AdventureRun::OpenCards(BattleId id, PlayerId player,
    DecisionRandom& random, RewardOptions options) {
  if (!session_ || !session_->awaitingCards.count(player)) return std::nullopt;
  const auto& assets = resources_.assets_.at(player);
  options.questionCard = assets.relics.count(UncommonRelic(12)) != 0;
  if (session_->type != RoomType::Boss && assets.upgradeNextReward) options.upgraded = true;
  const auto* offer = session_->content.OpenCards(id, player, random, options);
  return offer ? std::optional<AdventureCardOffer>{*offer} : std::nullopt;
}

bool AdventureRun::ChooseCard(BattleId id, PlayerId player, std::optional<std::size_t> selected) {
  if (!session_ || !session_->awaitingCards.count(player) ||
      !session_->content.ChooseCard(id, player, selected)) return false;
  // 仅导出本席位已确认的牌组；不能用 GameState 的战斗结束 HP 覆盖局外恢复。
  for (auto& seat : session_->game.players()) {
    if (seat.player != player) continue;
    auto& p = *resources_.Find(player);
    auto& assets = resources_.assets_.at(player);
    p.deck = std::move(seat.permanentDeck);
    if (selected) AdventureResources::OnCardAdded(p, assets, p.deck.back());
    if (session_->type != RoomType::Boss && assets.relics.count(ancient::C06)) {
      assets.upgradeNextReward = !selected;
    }
    p.canAddCard = p.deck.size() < 4096;
    break;
  }
  session_->awaitingCards.erase(player);
  if (session_->awaitingCards.empty()) CompleteBattle();
  return true;
}
}  // namespace cts::content
