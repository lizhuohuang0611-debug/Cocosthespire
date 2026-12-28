/***************************************************************************
  文件名称：GameState.cpp
  功    能：校验入场配置，写回终局生命值并处理选牌奖励。
  调用关系：应用层通过 GameState 提交房主发布的终局快照。
  说    明：仅持有永久记录，不依赖内部BattleState或战斗实例ID。
 ***************************************************************************/
#include "Core/Contracts/GameState.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace cts::battle {
namespace {
/***************************************************************************
  函数名称：ValidCard
  功    能：校验永久牌组条目引用的定义与升级形态。
  输入参数：content：可信定义库；entry：待校验的永久牌组条目。
  返 回 值：定义和形态有效且允许进入永久牌组时为 true。
  说    明：按实际形态检查战斗专用标记，升级条目必须有对应形态。
 ***************************************************************************/
bool ValidCard(const ContentRegistry& content, const DeckEntry& entry) {
  const auto* card = content.findCard(entry.definition);
  return card && card->id == entry.definition &&
         (!entry.upgraded || card->upgraded) &&
         !(entry.upgraded ? card->upgraded->battleOnly : card->base.battleOnly);
}
}  // namespace

/***************************************************************************
  函数名称：GameState::GameState
  功    能：校验并持有可信永久冒险记录。
  输入参数：content：提供可信定义和规则的内容库；players：参与本局的玩家列表。
  返 回 值：无。
  说    明：校验一至两名玩家的身份、生命值、牌组和遗物，任一非法项均抛出 std::invalid_argument。
 ***************************************************************************/
GameState::GameState(const ContentRegistry& content,
                     std::vector<PlayerSetup> players)
    : content_(content), players_(std::move(players)) {
  if (players_.empty() || players_.size() > 2)
    throw std::invalid_argument("Invalid seats");
  std::set<PlayerId> seen;
  for (const auto& player : players_) {
    const auto* character = content_.findCharacter(player.character);
    if (!seen.insert(player.player).second || !character ||
        character->id != player.character || player.maxHp <= 0 ||
        player.hp < 0 || player.hp > player.maxHp ||
        player.permanentDeck.size() > 4096)
      throw std::invalid_argument("Invalid adventure player");
    for (const auto& card : player.permanentDeck) {
      if (!ValidCard(content_, card))
        throw std::invalid_argument("Invalid permanent card");
    }
    for (const auto id : player.relics) {
      const auto* relic = content_.findRelic(id);
      if (!relic || relic->id != id)
        throw std::invalid_argument("Invalid relic");
    }
  }
}

/***************************************************************************
  函数名称：GameState::beginBattle
  功    能：生成入场配置并锁定场次。
  输入参数：battle：新场次；seed：随机种子；encounter：敌人定义列表；enemyHitsAllPlayers：兼容参数，当前忽略。
  返 回 值：成功时返回入场配置；场次、玩家或遭遇校验失败时为空。
  说    明：入场成功后登记已用场次并清除旧奖励，按席位数设置敌方攻击规则。
 ***************************************************************************/
std::optional<BattleSetup> GameState::beginBattle(
    BattleId battle, std::uint64_t seed,
    const std::vector<EnemyDefinitionId>& encounter,
    bool /*enemyHitsAllPlayers*/) {
  if (active_ || used_.count(battle) || encounter.empty() ||
      encounter.size() > 64 ||
      std::any_of(players_.begin(), players_.end(),
                  [](const auto& p) { return p.hp <= 0; }))
    return std::nullopt;
  for (const auto id : encounter) {
    const auto* enemy = content_.findEnemy(id);
    if (!enemy || enemy->id != id || enemy->maxHp <= 0) return std::nullopt;
  }
  BattleSetup setup{battle, seed, players_, encounter};
  setup.enemyHitsAllPlayers = setup.players.size() > 1;
  used_.insert(battle);
  active_ = battle;
  reward_battle_.reset();
  card_reward_groups_.clear();
  rewarded_.clear();
  return setup;
}

/***************************************************************************
  函数名称：GameState::applyTerminal
  功    能：一次性提交权威终局数据。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：终局通过校验并写回时为 true。
  说    明：胜利时为每个席位登记一组奖励，失败时传入空奖励表。
 ***************************************************************************/
bool GameState::applyTerminal(const BattleSnapshot& snapshot) {
  std::map<PlayerId, std::size_t> groups;
  if (snapshot.outcome == BattleOutcome::Victory) {
    for (const auto& player : players_) groups.emplace(player.player, 1);
  }
  return applyTerminal(snapshot, groups);
}

/***************************************************************************
  函数名称：GameState::applyTerminal
  功    能：校验终局和奖励授权，写回生命值。
  输入参数：snapshot：权威终局快照；cardRewardGroups：各席位获准领取的奖励组数。
  返 回 值：写回成功时为 true，场次不符或终局数据非法时为 false。
  说    明：先在副本中核对席位顺序和生命值，全部通过后交换记录并解除场次锁定。
 ***************************************************************************/
bool GameState::applyTerminal(
    const BattleSnapshot& snapshot,
    const std::map<PlayerId, std::size_t>& cardRewardGroups) {
  if (!active_ || *active_ != snapshot.stamp.battle ||
      snapshot.stamp.version == 0 || snapshot.pendingChoice ||
      !snapshot.outcome || snapshot.players.size() != players_.size())
    return false;
  const bool victory = *snapshot.outcome == BattleOutcome::Victory;
  if ((victory && snapshot.phase != BattlePhase::Victory) ||
      (!victory && (*snapshot.outcome != BattleOutcome::Defeat ||
                    snapshot.phase != BattlePhase::Defeat)) ||
      snapshot.enemies.empty() ||
      (victory &&
       std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(),
                   [](const auto& enemy) { return enemy.combatant.hp != 0; })))
    return false;
  if (!victory && !cardRewardGroups.empty()) return false;
  std::size_t authorizedSeats = 0;
  for (const auto& p : players_) {
    const auto it = cardRewardGroups.find(p.player);
    if (it != cardRewardGroups.end() && it->second != 0) ++authorizedSeats;
  }
  if (authorizedSeats != cardRewardGroups.size()) return false;
  auto staged = players_;
  for (std::size_t i = 0; i < staged.size(); ++i) {
    const auto& view = snapshot.players[i];
    if (view.player != staged[i].player || view.combatant.maxHp <= 0 ||
        view.combatant.hp < 0 || view.combatant.hp > view.combatant.maxHp ||
        (victory ? view.combatant.hp == 0 : view.combatant.hp != 0))
      return false;
    staged[i].hp = view.combatant.hp;
    staged[i].maxHp = view.combatant.maxHp;
  }
  card_reward_groups_ = cardRewardGroups;
  players_.swap(staged);
  reward_battle_ = card_reward_groups_.empty() ? std::nullopt : active_;
  active_.reset();
  return true;
}

/***************************************************************************
  函数名称：GameState::cancelBattle
  功    能：取消本场，保留战斗前记录。
  输入参数：battle：战斗场次。
  返 回 值：匹配并取消当前场次时为 true，否则为 false。
  说    明：清除活跃场次，已用编号仍保留。
 ***************************************************************************/
bool GameState::cancelBattle(BattleId battle) {
  if (!active_ || *active_ != battle) return false;
  active_.reset();
  return true;
}

/***************************************************************************
  函数名称：GameState::chooseCardReward
  功    能：验证并提交一次奖励选择。
  输入参数：battle：胜利场次；player：领取者；offers：可信候选；selected：从零开始的下标，空值表示跳过。
  返 回 值：成功登记领取或跳过时为 true。
  说    明：转交分组入口处理第 0 组。
 ***************************************************************************/
bool GameState::chooseCardReward(BattleId battle, PlayerId player,
                                 const std::vector<DeckEntry>& offers,
                                 std::optional<std::size_t> selected) {
  return chooseCardReward(battle, player, 0, offers, selected);
}

/***************************************************************************
  函数名称：GameState::chooseCardReward
  功    能：处理指定席位的一组卡牌奖励。
  输入参数：battle：胜利场次；player：领取者；group：从零开始的组号；offers：可信候选；selected：所选下标，空值表示跳过。
  返 回 值：成功登记时为 true，授权或选择无效时为 false。
  说    明：校验授权、重复领取和牌组容量后更新副本，跳过也会消耗该组。
 ***************************************************************************/
bool GameState::chooseCardReward(BattleId battle, PlayerId player,
                                 std::size_t group,
                                 const std::vector<DeckEntry>& offers,
                                 std::optional<std::size_t> selected) {
  if (active_ || reward_battle_ != battle) return false;
  const auto authorized = card_reward_groups_.find(player);
  if (authorized == card_reward_groups_.end() || group >= authorized->second)
    return false;
  auto& resolved = rewarded_[player];
  if (resolved.count(group)) return false;
  auto found = std::find_if(
      players_.begin(), players_.end(),
      [player](const auto& entry) { return entry.player == player; });
  if (found == players_.end() ||
      (selected &&
       (*selected >= offers.size() || !ValidCard(content_, offers[*selected]) ||
        found->permanentDeck.size() >= 4096)))
    return false;
  auto deck = found->permanentDeck;
  if (selected) deck.push_back(offers[*selected]);
  resolved.insert(group);
  found->permanentDeck.swap(deck);
  return true;
}

/***************************************************************************
  函数名称：GameState::players
  功    能：返回永久状态值副本。
  输入参数：无。
  返 回 值：当前永久冒险记录。
  说    明：按值复制各席位记录，调用者可独立修改副本。
 ***************************************************************************/
std::vector<PlayerSetup> GameState::players() const { return players_; }
}  // namespace cts::battle
