/***************************************************************************
  文件名称：GameSession.cpp
  功    能：实现维护单机冒险、战斗客户端与地图显示缓存。
  调用关系：由地图、战斗和奖励场景调用，
            通过 AdventureRun 和 AdventureBattleClient 修改局内进度。
  说    明：地图和牌组缓存供显示使用，重置时先销毁借用冒险对象的客户端。
 ***************************************************************************/
#include "Common/GameSession.h"

#include "Common/RunHistory.h"

#include <algorithm>
#include <exception>
#include <set>
#include <string>
#include <utility>

#include "Common/ReplayLocal.h"
#include "Common/TutorialScenario.h"
#include "Content/BattleContent.h"
#include "Content/CardDescriptions.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicRegistry.h"

namespace cocosthespire {
namespace {

/***************************************************************************
  函数名称：ToNodeType
  功    能：转为节点类型。
  输入参数：type：要处理的类别。
  返 回 值：房间类型。
  说    明：用于应用公共层中的维护单机冒险、战斗客户端与地图显示缓存。
 ***************************************************************************/
NodeType ToNodeType(cts::content::RoomType type) {
  switch (type) {
    case cts::content::RoomType::Monster:
      return NodeType::kBattle;
    case cts::content::RoomType::Event:
      return NodeType::kEvent;
    case cts::content::RoomType::Shop:
      return NodeType::kShop;
    case cts::content::RoomType::Campfire:
      return NodeType::kRest;
    case cts::content::RoomType::Elite:
      return NodeType::kElite;
    case cts::content::RoomType::Chest:
      return NodeType::kTreasure;
    case cts::content::RoomType::Boss:
      return NodeType::kBoss;
    case cts::content::RoomType::Dragon:
      return NodeType::kDragon;
  }
  return NodeType::kBattle;
}

/***************************************************************************
  函数名称：ToCharacterId
  功    能：转为角色编号。
  输入参数：id：待定位的角色定义编号。
  返 回 值：角色编号。
  说    明：用于应用公共层中的维护单机冒险、战斗客户端与地图显示缓存。
 ***************************************************************************/
CharacterId ToCharacterId(cts::battle::CharacterDefinitionId id) {
  switch (static_cast<std::uint32_t>(id)) {
    case 2:
      return CharacterId::kSilent;
    case 3:
      return CharacterId::kRonin;
    default:
      return CharacterId::kIronclad;
  }
}

/***************************************************************************
  函数名称：ToCharacterData
  功    能：转为角色数据。
  输入参数：hero：角色节点。
  返 回 值：角色信息。
  说    明：处理过程中调用 ToCharacterId、GameSession::BuildCardData。
 ***************************************************************************/
CharacterData ToCharacterData(const cts::content::CharacterInfo& hero) {
  CharacterData data;
  data.definition_id = static_cast<std::uint32_t>(hero.id);
  data.id = ToCharacterId(hero.id);
  data.name = std::string(hero.name);
  data.max_hp = hero.definition ? hero.definition->baseMaxHp : 80;
  data.starting_relic = std::string(hero.relicName);
  switch (data.id) {
    case CharacterId::kSilent:
      data.title = "静默猎手";
      data.mechanic = "以毒和敏捷持续消耗敌人，靠抽牌与连击掌控节奏。";
      break;
    case CharacterId::kRonin:
      data.title = "浪人";
      data.mechanic = "在预备与专注之间切换，利用专注与撕裂打出连段。";
      break;
    default:
      data.title = "铁甲战士";
      data.mechanic = "力量与格挡并重，通过消耗生命换取爆发。";
      break;
  }
  if (hero.definition.has_value()) {
    for (const auto& entry : hero.definition->starterDeck) {
      data.starting_deck.push_back(GameSession::BuildCardData(entry));
    }
  }
  return data;
}

}  // namespace

/***************************************************************************
  函数名称：RunMap::Find
  功    能：按节点编号查找地图显示数据。
  输入参数：id：待定位的数值。
  返 回 值：借用节点指针，找不到时返回 nullptr。
  说    明：节点列表更新后需重新查找。
 ***************************************************************************/
const MapNode* RunMap::Find(int id) const {
  for (const auto& node : nodes_) {
    if (node.id == id) {
      return &node;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：RunMap::AvailableNodes
  功    能：取得可用节点。
  输入参数：current_id：当前编号。
  返 回 值：数值列表。
  说    明：处理过程中调用 Find。
 ***************************************************************************/
std::vector<int> RunMap::AvailableNodes(int current_id) const {
  std::vector<int> result;
  if (current_id < 0) {
    for (const auto& node : nodes_) {
      if (node.floor == 1) {
        result.push_back(node.id);
      }
    }
    return result;
  }
  const MapNode* current = Find(current_id);
  if (current != nullptr) {
    result = current->next;
  }
  return result;
}

/***************************************************************************
  函数名称：GameSession::Get
  功    能：取得正式单机共享会话。
  输入参数：无。
  返 回 值：共享 GameSession 对象的引用。
  说    明：首领测试和教程另建独立会话。
 ***************************************************************************/
GameSession& GameSession::Get() {
  static GameSession session;
  return session;
}

/***************************************************************************
  函数名称：GameSession::BuildCharacterData
  功    能：根据定义编号构造角色显示数据。
  输入参数：definition_id：内容定义编号。
  返 回 值：角色信息。
  说    明：界面使用该数据展示角色。
 ***************************************************************************/
CharacterData GameSession::BuildCharacterData(std::uint32_t definition_id) {
  const auto* hero = cts::content::FindCharacterInfo(
      static_cast<battle::CharacterDefinitionId>(definition_id));
  return hero == nullptr ? CharacterData() : ToCharacterData(*hero);
}

/***************************************************************************
  函数名称：GameSession::CreateBossTest
  功    能：创建独立的首领测试会话。
  输入参数：config：本次操作的配置。
  返 回 值：由调用方持有的临时会话，创建失败时为空。
  说    明：测试使用独立会话，不改动正式单机进度。
 ***************************************************************************/
std::unique_ptr<GameSession> GameSession::CreateBossTest(
    const BossTestConfig& config) {
  using namespace cts::content;
  constexpr battle::PlayerId player{1};
  const auto* hero = FindCharacterInfo(config.character);
  if (hero == nullptr || !hero->definition) {
    return nullptr;
  }

  StageMap map;
  map.stage = 4;
  auto room = RoomType::Dragon;
  std::optional<EncounterGroup> test_encounter;
  if (const auto* group = std::get_if<EncounterGroup>(&config.encounter)) {
    map.stage = group->stage;
    room = group->pool == EncounterPool::Elite ? RoomType::Elite
                                               : RoomType::Monster;
    test_encounter = *group;
  } else if (const auto* boss = std::get_if<StageBoss>(&config.encounter)) {
    const auto& bosses = StageBosses();
    const auto it =
        std::find_if(bosses.begin(), bosses.end(),
                     [&](const auto& entry) { return entry.boss == *boss; });
    if (it == bosses.end()) {
      return nullptr;
    }
    map.boss = *boss;
    map.stage = it->stage;
    room = RoomType::Boss;
  }
  // 独立入口只有一层，仍使用正式房型与阶段。
  map.nodes.push_back({3, 1, room, {}});

  AdventureSeat seat{player, config.character, std::nullopt};
  std::optional<PotionId> potion;
  if (config.custom) {
    if (config.custom_deck.empty() ||
        config.custom_deck.size() >
            static_cast<std::size_t>(kCustomDeckLimit)) {
      return nullptr;
    }
    for (const auto& entry : config.custom_deck) {
      const auto* info = FindCardInfo(entry.definition);
      if (info == nullptr || !info->CanPlayForm(entry.upgraded)) {
        return nullptr;
      }
    }
    const int hp = hero->definition->baseMaxHp;
    AncientResult build{hero->starterRelic, config.custom_deck, hp, hp};
    seat.ancient = std::move(build);
  } else if (config.practice) {
    // 复用正式已确认开局构筑的输入结构。起始遗物已持有，不再额外加先古遗物。
    const int hp = hero->definition->baseMaxHp + 60;
    AncientResult build{hero->starterRelic, hero->definition->starterDeck, hp,
                        hp};
    for (auto& entry : build.deck) {
      const auto upgraded = NextCardUpgrade(entry);
      if (!upgraded) {
        return nullptr;
      }
      entry = *upgraded;
    }
    const auto extra = [&](std::uint16_t number) {
      const auto id = CardId(hero->pool, number);
      const auto* info = FindCardInfo(id);
      if (info == nullptr || !info->IsCharacterReward(false) ||
          !info->CanPlayForm(true)) {
        return false;
      }
      build.deck.push_back({id, true});
      return true;
    };
    switch (hero->pool) {
      case CardPool::Ironclad:
        if (!extra(109) || !extra(117) || !extra(202)) return nullptr;
        potion = PotionId::BloodPotion;
        break;
      case CardPool::Silent:
        if (!extra(111) || !extra(114) || !extra(202)) return nullptr;
        potion = PotionId::PoisonPotion;
        break;
      case CardPool::Ronin:
        if (!extra(108) || !extra(111) || !extra(206)) return nullptr;
        potion = PotionId::FocusTincture;
        break;
      default:
        return nullptr;
    }
    if (potion) {
      const auto* info = FindPotionInfo(*potion);
      if (info == nullptr || !info->rarity ||
          FindPotionBattleDefinition(
              static_cast<battle::PotionDefinitionId>(*potion)) == nullptr) {
        return nullptr;
      }
      build.potionRequest = info->rarity;
    }
    seat.ancient = std::move(build);
  }

  try {
    auto session = std::unique_ptr<GameSession>(new GameSession());
    session->character_ = ToCharacterData(*hero);
    session->run_ = std::make_unique<AdventureRun>(
        std::vector<AdventureSeat>{std::move(seat)}, std::move(map),
        config.seed, std::set<EventId>{}, AdventureBalance{},
        AdventureMode::BattleTest, test_encounter);
    session->battle_client_ =
        std::make_unique<AdventureBattleClient>(*session->run_, player);
    if (potion && (!session->run_->OfferPotion(player, *potion) ||
                   !session->run_->ResolvePotion(player, true))) {
      return nullptr;
    }
    if (!session->EnterNode(0) || !session->BeginBattleWithSeed(config.seed)) {
      return nullptr;
    }
    return session;
  } catch (const std::exception&) {
    return nullptr;
  }
}

/***************************************************************************
  函数名称：GameSession::CreateTutorial
  功    能：创建独立的教学会话。
  输入参数：seed：用于复现随机序列的种子。
  返 回 值：由调用方持有的教学会话，初始化失败时为空。
  说    明：使用固定路线和事件，沿用正式战斗与结算入口。
 ***************************************************************************/
std::unique_ptr<GameSession> GameSession::CreateTutorial(unsigned seed) {
  if (seed != kTutorialSeed) return nullptr;
  auto session = std::unique_ptr<GameSession>(new GameSession(true));
  session->StartNewRun(BuildCharacterData(static_cast<std::uint32_t>(
                           cts::content::kIroncladCharacter)),
                       seed);
  if (!session->HasRun()) {
    return nullptr;
  }
  return session;
}

/***************************************************************************
  函数名称：GameSession::BuildCardData
  功    能：将牌组条目转换为显示数据。
  输入参数：entry：当前记录。
  返 回 值：对应的卡面数据。
  说    明：按牌组条目区分基础与升级形态。
 ***************************************************************************/
CardData GameSession::BuildCardData(battle::DeckEntry entry) {
  const auto* info = cts::content::FindCardInfo(entry.definition);
  if (info) return ToCardData(*info, entry.upgraded);
  CardData data;
  data.definition_id = static_cast<std::uint32_t>(entry.definition);
  data.upgraded = entry.upgraded;
  data.unplayable = true;
  data.name = data.description = cts::content::DescribeCard(entry);
  return data;
}

/***************************************************************************
  函数名称：GameSession::StartNewRun
  功    能：按角色、种子和先古选择启动新局。
  输入参数：character：角色定义编号；seed：用于复现随机序列的种子；ancient：先古遗物的选择结果。
  返 回 值：无。
  说    明：先重置旧会话，生成首章地图，应用层随机序列与战斗随机流分开。
 ***************************************************************************/
void GameSession::StartNewRun(
    const CharacterData& character, unsigned seed,
    std::optional<cts::content::AncientResult> ancient) {
  Reset();
  character_ = character;
  seed_ = seed;
  random_ = std::make_unique<UiRandom>(static_cast<std::uint64_t>(seed) *
                                           0x9E3779B97F4A7C15ULL +
                                       0x5DEECE66DULL);
  auto stage = cts::content::GenerateStageMap(1, seed);
  if (!stage) {
    return;
  }
  if (IsTutorial()) {
    using cts::content::RoomType;
    const auto linked = [&](int from, int to) {
      if (static_cast<std::size_t>(from) >= stage->nodes.size() ||
          static_cast<std::size_t>(to) >= stage->nodes.size())
        return false;
      const auto& node = stage->nodes[from];
      return stage->nodes[to].floor == node.floor + 1 &&
             std::find(node.next.begin(), node.next.end(), to) !=
                 node.next.end();
    };
    if (seed != kTutorialSeed || !linked(kTutorialNode, kTutorialRelicNode) ||
        !linked(kTutorialRelicNode, kTutorialPotionNode) ||
        !linked(kTutorialPotionNode, kTutorialFinalNode) ||
        stage->nodes[kTutorialNode].floor != 1 ||
        stage->nodes[kTutorialNode].type != RoomType::Monster ||
        stage->nodes[kTutorialFinalNode].type != RoomType::Monster)
      return;
    stage->nodes[kTutorialRelicNode].type = RoomType::Event;
    stage->nodes[kTutorialPotionNode].type = RoomType::Event;
  }
  try {
    cts::content::AdventureSeat seat;
    seat.player = battle::PlayerId{1};
    seat.character =
        static_cast<battle::CharacterDefinitionId>(character.definition_id);
    seat.ancient = std::move(ancient);
    run_ = std::make_unique<cts::content::AdventureRun>(
        std::vector<cts::content::AdventureSeat>{seat}, std::move(*stage), seed,
        std::set<cts::content::EventId>{}, cts::content::AdventureBalance{},
        IsTutorial() ? cts::content::AdventureMode::Tutorial
                     : cts::content::AdventureMode::Campaign);
    if (!IsTutorial()) run_->SetReplayCapture(OpenLocalReplayRecorder());
    battle_client_ = std::make_unique<cts::content::AdventureBattleClient>(
        *run_, battle::PlayerId{1});
  } catch (const std::exception&) {
    battle_client_.reset();
    run_.reset();
    return;
  }
  current_node_ = -1;
  next_battle_id_ = 1;
  active_battle_.reset();
  finished_battle_.reset();
  abandoned_hp_.reset();
  cards_played_ = 0;
  damage_dealt_ = 0;
  RefreshCaches();
}

/***************************************************************************
  函数名称：GameSession::Reset
  功    能：释放当前单机会话并清空界面缓存。
  输入参数：无。
  返 回 值：无。
  说    明：先释放借用 AdventureRun 的战斗客户端，再释放冒险对象。
 ***************************************************************************/
void GameSession::Reset() {
  battle_client_.reset();
  run_.reset();
  random_.reset();
  character_ = CharacterData();
  map_.SetNodes({});
  deck_.clear();
  relics_.clear();
  seed_ = 0;
  current_node_ = -1;
  next_battle_id_ = 1;
  active_battle_.reset();
  finished_battle_.reset();
  abandoned_hp_.reset();
  cards_played_ = 0;
  damage_dealt_ = 0;
  ClearRoomEntry();
  room_transaction_open_ = false;
  event_victory_unsaved_ = false;
  resume_room_ = false;
}

/***************************************************************************
  函数名称：GameSession::RefreshCaches
  功    能：从冒险数据更新地图和界面资源。
  输入参数：无。
  返 回 值：无。
  说    明：地图列号从内容层的 1 起始转换为界面的 0 起始。
 ***************************************************************************/
void GameSession::RefreshCaches() {
  if (!run_) {
    map_.SetNodes({});
    deck_.clear();
    relics_.clear();
    return;
  }

  const auto& stage_map = run_->Rooms().Rooms().Map();
  std::vector<MapNode> nodes;
  nodes.reserve(stage_map.nodes.size());
  for (std::size_t i = 0; i < stage_map.nodes.size(); ++i) {
    const auto& source = stage_map.nodes[i];
    MapNode node;
    node.id = static_cast<int>(i);
    node.floor = source.floor;
    node.column = source.column - 1;
    node.type = ToNodeType(source.type);
    node.next.reserve(source.next.size());
    for (const auto next : source.next) {
      node.next.push_back(static_cast<int>(next));
    }
    node.cleared = run_->Rooms().Rooms().Visited(i).has_value() &&
                   static_cast<int>(i) != current_node_;
    nodes.push_back(std::move(node));
  }
  map_.SetNodes(std::move(nodes));

  deck_.clear();
  relics_.clear();
  const auto& players = run_->Resources().Players();
  if (!players.empty()) {
    for (const auto& entry : players.front().deck) {
      // 即使某个定义暂时无法显示，也保留原牌组下标供营地、商店提交。
      deck_.push_back(BuildCardData(entry));
    }
  }
  if (const auto* assets = run_->Resources().Assets(battle::PlayerId{1})) {
    for (const auto id : assets->acquisitionOrder) {
      if (const auto* record = cts::content::LookupRelic(id)) {
        relics_.push_back(std::string(record->name));
      }
    }
  }
}

/***************************************************************************
  函数名称：GameSession::hp
  功    能：查询本地玩家的当前生命值。
  输入参数：无。
  返 回 值：当前生命值，缺少冒险或玩家时为零。
  说    明：从冒险资源的首个席位读取。
 ***************************************************************************/
int GameSession::hp() const {
  if (!run_ || run_->Resources().Players().empty()) {
    return 0;
  }
  return run_->Resources().Players().front().hp;
}

/***************************************************************************
  函数名称：GameSession::max_hp
  功    能：查询本地玩家的生命上限。
  输入参数：无。
  返 回 值：生命上限，缺少冒险或玩家时为零。
  说    明：从冒险资源的首个席位读取。
 ***************************************************************************/
int GameSession::max_hp() const {
  if (!run_ || run_->Resources().Players().empty()) {
    return 0;
  }
  return run_->Resources().Players().front().maxHp;
}

/***************************************************************************
  函数名称：GameSession::gold
  功    能：查询本地玩家的金币数量。
  输入参数：无。
  返 回 值：当前金币，缺少冒险或玩家时为零。
  说    明：从冒险资源的首个席位读取。
 ***************************************************************************/
int GameSession::gold() const {
  if (!run_ || run_->Resources().Players().empty()) {
    return 0;
  }
  return run_->Resources().Players().front().gold;
}

/***************************************************************************
  函数名称：GameSession::floor_number
  功    能：查询当前房间所在楼层。
  输入参数：无。
  返 回 值：楼层号，节点不存在时为零。
  说    明：按当前节点编号查询地图投影。
 ***************************************************************************/
int GameSession::floor_number() const {
  const MapNode* node = map_.Find(current_node_);
  return node == nullptr ? 0 : node->floor;
}

/***************************************************************************
  函数名称：GameSession::act
  功    能：查询界面使用的章节序号。
  输入参数：无。
  返 回 值：从零起始的序号，无冒险时为零。
  说    明：由内容层的章节号减一得到。
 ***************************************************************************/
int GameSession::act() const {
  if (!run_) {
    return 0;
  }
  return run_->Rooms().Rooms().Map().stage - 1;
}

/***************************************************************************
  函数名称：GameSession::normal_battles
  功    能：查询普通战斗次数。
  输入参数：无。
  返 回 值：当前计数，无冒险时为零。
  说    明：从房间进度读取。
 ***************************************************************************/
int GameSession::normal_battles() const {
  if (!run_) {
    return 0;
  }
  return run_->Rooms().Rooms().NormalBattles();
}

/***************************************************************************
  函数名称：GameSession::IsFinalMap
  功    能：判断是否已进入最终地图。
  输入参数：无。
  返 回 值：本局处于第四章时为 true，否则为 false。
  说    明：使用冒险的实际章节号判断。
 ***************************************************************************/
bool GameSession::IsFinalMap() const {
  return run_ != nullptr && run_->Rooms().Rooms().Map().stage == 4;
}

/***************************************************************************
  函数名称：GameSession::IsDead
  功    能：判断本地玩家生命是否耗尽。
  输入参数：无。
  返 回 值：生命值小于或等于零时为 true。
  说    明：无玩家数据时 hp 返回零。
 ***************************************************************************/
bool GameSession::IsDead() const { return hp() <= 0; }

/***************************************************************************
  函数名称：GameSession::current_node_type
  功    能：查询当前房间的实际类型。
  输入参数：无。
  返 回 值：已访问房间或地图节点的类型，缺失时按战斗房间处理。
  说    明：优先使用访问记录。
 ***************************************************************************/
NodeType GameSession::current_node_type() const {
  if (run_ && current_node_ >= 0) {
    const auto room = run_->Rooms().Rooms().Visited(
        static_cast<cts::content::MapNodeId>(current_node_));
    if (room) {
      return ToNodeType(room->type);
    }
  }
  const MapNode* node = map_.Find(current_node_);
  return node == nullptr ? NodeType::kBattle : node->type;
}

/***************************************************************************
  函数名称：GameSession::EnterNode
  功    能：尝试进入指定地图节点。
  输入参数：id：待定位的数值。
  返 回 值：实际房间结果，无法进入时为空。
  说    明：成功后更新地图和永久资源的显示缓存。
 ***************************************************************************/
std::optional<cts::content::RoomResult> GameSession::EnterNode(int id) {
  if (!run_ || id < 0 || (room_transaction_open_ && id != current_node_)) {
    return std::nullopt;
  }
  std::optional<cts::content::EventId> fixed_event;
  if (IsTutorial()) {
    const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
    if (assets == nullptr) return std::nullopt;
    if (id == kTutorialRelicNode && current_node_ == kTutorialNode)
      fixed_event = kTutorialRelicEvent;
    else if (id == kTutorialPotionNode && current_node_ == kTutorialRelicNode &&
             assets->relics.count(kTutorialRelic))
      fixed_event = kTutorialPotionEvent;
    else if (!((id == kTutorialNode && current_node_ == -1) ||
               (id == kTutorialFinalNode &&
                current_node_ == kTutorialPotionNode &&
                assets->potions.held() ==
                    std::vector<cts::content::PotionId>{kTutorialPotion})))
      return std::nullopt;
  }
  std::optional<cts::content::RoomResult> room;
  try {
    const auto node = static_cast<cts::content::MapNodeId>(id);
    room = fixed_event ? run_->EnterTutorialEvent(node, *fixed_event)
                       : run_->Enter(node);
  } catch (const std::exception&) {
    return std::nullopt;
  }
  if (!room) {
    return std::nullopt;
  }
  const bool same_room = current_node_ == id;
  current_node_ = id;
  if (!same_room) {
    ClearRoomEntry();
    room_transaction_open_ = room->type == cts::content::RoomType::Shop ||
                             room->type == cts::content::RoomType::Event;
    event_victory_unsaved_ = false;
  }
  RefreshCaches();
  // 仅新入场（包括缺少续房标记的旧战斗存档）捕获快照。重开时不覆盖已存在的检查点。
  if (!IsTutorial() &&
      (!same_room || (!room_entry_ && CurrentRoomNeedsResume())) &&
      random_ != nullptr) {
    if (auto checkpoint = run_->Checkpoint()) {
      room_entry_ =
          RoomEntrySnapshot{std::move(*checkpoint), id,
                            next_battle_id_,        cards_played_,
                            damage_dealt_,          random_->SaveState()};
    }
  }
  return room;
}

/***************************************************************************
  函数名称：GameSession::BeginBattle
  功    能：使用当前房间启动一场战斗。
  输入参数：无。
  返 回 值：开场成功时为 true，否则为 false。
  说    明：按整局种子及下一场编号派生战斗种子。
 ***************************************************************************/
bool GameSession::BeginBattle() {
  const std::uint64_t battle_seed = (static_cast<std::uint64_t>(seed_) << 32) ^
                                    (next_battle_id_ * 0x9E3779B97F4A7C15ULL) ^
                                    0xA5A5A5A5ULL;
  return BeginBattleWithSeed(battle_seed);
}

/***************************************************************************
  函数名称：GameSession::BeginBattleWithSeed
  功    能：使用给定种子启动当前房间的战斗。
  输入参数：battle_seed：当前场次的随机种子。
  返 回 值：收到有效开场帧时为 true，否则为 false。
  说    明：已有活跃战斗、缺少房间、开场异常或技术停止均视为失败。
 ***************************************************************************/
bool GameSession::BeginBattleWithSeed(std::uint64_t battle_seed) {
  if (!run_ || !battle_client_ || active_battle_ ||
      !run_->Rooms().Rooms().Current()) {
    return false;
  }
  const battle::BattleId id{next_battle_id_++};
  battle::BattleStartResult result;
  try {
    result = battle_client_->start(id, battle_seed);
  } catch (const std::exception&) {
    return false;
  }
  if (result.error || result.update.stopped || !result.update.frame) {
    return false;
  }
  active_battle_ = id;
  finished_battle_.reset();
  return true;
}

/***************************************************************************
  函数名称：GameSession::DebugWinBattle
  功    能：调试胜利战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、battle_client_->debugWin。
 ***************************************************************************/
bool GameSession::DebugWinBattle() {
  if (IsTutorial() || !battle_client_ || !active_battle_) {
    return false;
  }
  return battle_client_->debugWin();
}

/***************************************************************************
  函数名称：GameSession::DebugAddGold
  功    能：调试添加金币。
  输入参数：amount：增减的金币数量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、run_->DebugAddGold、RefreshCaches。
 ***************************************************************************/
bool GameSession::DebugAddGold(int amount) {
  if (IsTutorial() || !run_ || !run_->DebugAddGold(amount)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::FinishBattle
  功    能：将权威终局交回冒险流程。
  输入参数：无。
  返 回 值：结算成功时为 true，否则为 false。
  说    明：记录已完成的场次，清除活跃标记，必要时归档战报并刷新缓存。
 ***************************************************************************/
bool GameSession::FinishBattle() {
  if (!run_ || !battle_client_ || !active_battle_) {
    return false;
  }
  std::optional<cts::content::BattleSettlement> settlement;
  try {
    settlement = battle_client_->finish(*active_battle_);
  } catch (const std::exception&) {
    return false;
  }
  if (!settlement) {
    return false;
  }
  finished_battle_ = active_battle_;
  active_battle_.reset();
  card_reward_rarity_.reset();
  if (room_transaction_open_ && current_node_type() == NodeType::kEvent &&
      settlement->outcome == cts::battle::BattleOutcome::Victory) {
    // 获胜后不允许战前快照再次写盘；普通事件战可能还有无法写入检查点的战利品选牌。
    ClearRoomEntry();
    event_victory_unsaved_ = true;
  }
  if (settlement->outcome == battle::BattleOutcome::Defeat || run_->Won())
    ArchiveTerminalStatistics();
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::ArchiveTerminalStatistics
  功    能：归档本局终局统计。
  输入参数：无。
  返 回 值：无。
  说    明：将统计交给本地战报记录流程。
 ***************************************************************************/
void GameSession::ArchiveTerminalStatistics() const noexcept {
  if (!run_ || IsTutorial()) return;
  try {
    (void)ArchiveTerminalRun(run_->Statistics());
  } catch (const std::exception&) {
    // 历史记录写入失败也要保留实际终局结算。
  }
}

/***************************************************************************
  函数名称：GameSession::PendingCardRewardGroup
  功    能：取得待处理牌奖励分组。
  输入参数：无。
  返 回 值：数量，未取得结果时为空。
  说    明：处理过程中调用 run_->PendingCardRewardGroup。
 ***************************************************************************/
std::optional<std::size_t> GameSession::PendingCardRewardGroup() const {
  return run_ && finished_battle_
             ? run_->PendingCardRewardGroup(battle::PlayerId{1})
             : std::nullopt;
}

/***************************************************************************
  函数名称：GameSession::OpenCardRewards
  功    能：打开牌奖励。
  输入参数：group：当前处理的组号。
  返 回 值：冒险牌候选奖励，未取得结果时为空。
  说    明：处理过程中调用 PendingCardRewardGroup、current_node_type、random_->uniformIndex。
 ***************************************************************************/
std::optional<cts::content::AdventureCardOffer> GameSession::OpenCardRewards(
    std::size_t group) {
  if (!random_ || PendingCardRewardGroup() != group) {
    return std::nullopt;
  }
  cts::content::RewardOptions options;
  const NodeType type = current_node_type();
  if (type == NodeType::kBattle || type == NodeType::kElite) {
    // 重开同一组不再消耗品质随机数；每个独立组首次打开才确定品质。
    if (!card_reward_rarity_ || card_reward_rarity_->first != group) {
      const auto rarity = random_->uniformIndex(3) == 0
                              ? cts::content::Rarity::Uncommon
                              : cts::content::Rarity::Common;
      card_reward_rarity_.emplace(group, rarity);
    }
    options.rarity = card_reward_rarity_->second;
  }
  return run_->OpenCards(*finished_battle_, battle::PlayerId{1}, group,
                         *random_, options);
}

/***************************************************************************
  函数名称：GameSession::ChooseCard
  功    能：选择牌。
  输入参数：selected：已选中的条目；group：当前处理的组号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->ChooseCard、RefreshCaches。
 ***************************************************************************/
bool GameSession::ChooseCard(std::optional<std::size_t> selected,
                             std::size_t group) {
  if (!run_ || !finished_battle_) {
    return false;
  }
  if (!run_->ChooseCard(*finished_battle_, battle::PlayerId{1}, group,
                        selected)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::OpenRelics
  功    能：计算可选遗物奖励候选中的打开遗物。
  输入参数：无。
  返 回 值：遗物奖励候选，未取得结果时为空。
  说    明：处理过程中调用 run_->OpenRelics。
 ***************************************************************************/
std::optional<cts::content::RelicOffer> GameSession::OpenRelics() {
  if (!run_) {
    return std::nullopt;
  }
  return run_->OpenRelics(battle::PlayerId{1});
}

/***************************************************************************
  函数名称：GameSession::ChooseRelic
  功    能：选择遗物。
  输入参数：slot：目标槽位的索引；copy_target：复制目标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、run_->ChooseRelic、RefreshCaches。
 ***************************************************************************/
bool GameSession::ChooseRelic(std::optional<std::size_t> slot,
                              std::optional<std::size_t> copy_target) {
  if (!run_) {
    return false;
  }
  const auto current = run_->Rooms().Rooms().Current();
  if (!current) {
    return false;
  }
  const int stage = run_->Rooms().Rooms().Map().stage;
  if (!run_->ChooseRelic(battle::PlayerId{1}, stage, *current, slot,
                         copy_target)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::OpenBossRelics
  功    能：打开首领遗物。
  输入参数：无。
  返 回 值：首领遗物候选，未取得结果时为空。
  说    明：处理过程中调用 run_->OpenBossRelics。
 ***************************************************************************/
std::optional<cts::content::BossRelicOffer> GameSession::OpenBossRelics() {
  if (!run_) {
    return std::nullopt;
  }
  return run_->OpenBossRelics(battle::PlayerId{1});
}

/***************************************************************************
  函数名称：GameSession::ChooseBossRelic
  功    能：选择首领遗物。
  输入参数：id：遗物定义编号；targets：按选择顺序提供的目标集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->OpenBossRelics、run_->ChooseBossRelic、RefreshCaches。
 ***************************************************************************/
bool GameSession::ChooseBossRelic(battle::RelicDefinitionId id,
                                  const std::vector<std::size_t>& targets) {
  if (!run_) {
    return false;
  }
  const auto offer = run_->OpenBossRelics(battle::PlayerId{1});
  if (!offer) {
    return false;
  }
  if (!run_->ChooseBossRelic(battle::PlayerId{1}, offer->boss, id, targets)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::OpenShopStock
  功    能：打开商店库存。
  输入参数：无。
  返 回 值：商店库存，未取得结果时为空。
  说    明：处理过程中调用 run_->Stock。
 ***************************************************************************/
std::optional<cts::content::ShopStock> GameSession::OpenShopStock() const {
  if (!run_) {
    return std::nullopt;
  }
  return run_->Stock(battle::PlayerId{1});
}

/***************************************************************************
  函数名称：GameSession::BuyShopCard
  功    能：购买商店牌。
  输入参数：slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、rooms.Current、run_->BuyCard。
 ***************************************************************************/
bool GameSession::BuyShopCard(std::size_t slot) {
  if (!run_) {
    return false;
  }
  const auto& rooms = run_->Rooms().Rooms();
  const auto node = rooms.Current();
  if (!node) {
    return false;
  }
  if (!run_->BuyCard(battle::PlayerId{1}, rooms.Map().stage, *node, slot)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::BuyShopPotion
  功    能：购买商店药水。
  输入参数：slot：目标槽位的索引；replace：替换的库存槽位。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、rooms.Current、run_->BuyPotion。
 ***************************************************************************/
bool GameSession::BuyShopPotion(std::size_t slot,
                                std::optional<std::size_t> replace) {
  if (!run_) {
    return false;
  }
  const auto& rooms = run_->Rooms().Rooms();
  const auto node = rooms.Current();
  if (!node) {
    return false;
  }
  if (!run_->BuyPotion(battle::PlayerId{1}, rooms.Map().stage, *node, slot,
                       replace)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::ShopRemovalPrice
  功    能：取得商店移除价格。
  输入参数：无。
  返 回 值：数值，未取得结果时为空。
  说    明：处理过程中调用 run_->RemovalPrice。
 ***************************************************************************/
std::optional<int> GameSession::ShopRemovalPrice() const {
  if (!run_) {
    return std::nullopt;
  }
  return run_->RemovalPrice(battle::PlayerId{1});
}

/***************************************************************************
  函数名称：GameSession::RemoveShopCard
  功    能：移除商店牌。
  输入参数：deck_index：牌组索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、rooms.Current、run_->RemoveAtShop。
 ***************************************************************************/
bool GameSession::RemoveShopCard(std::size_t deck_index) {
  if (!run_) {
    return false;
  }
  const auto& rooms = run_->Rooms().Rooms();
  const auto node = rooms.Current();
  if (!node) {
    return false;
  }
  if (!run_->RemoveAtShop(battle::PlayerId{1}, rooms.Map().stage, *node,
                          deck_index)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::ShopMember
  功    能：商店成员。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Resources、cts::content::ShopRelic。
 ***************************************************************************/
bool GameSession::ShopMember() const {
  if (!run_) {
    return false;
  }
  const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
  return assets != nullptr &&
         assets->relics.count(cts::content::ShopRelic(9)) != 0;
}

/***************************************************************************
  函数名称：GameSession::held_potions
  功    能：取得持有药水。
  输入参数：无。
  返 回 值：药水编号列表。
  说    明：处理过程中调用 run_->Resources、assets->potions.held。
 ***************************************************************************/
std::vector<cts::content::PotionId> GameSession::held_potions() const {
  if (!run_) {
    return {};
  }
  const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
  return assets == nullptr ? std::vector<cts::content::PotionId>{}
                           : assets->potions.held();
}

/***************************************************************************
  函数名称：GameSession::potion_capacity
  功    能：取得药水容量。
  输入参数：无。
  返 回 值：药水容量。
  说    明：处理过程中调用 run_->Resources、assets->potions.capacity。
 ***************************************************************************/
int GameSession::potion_capacity() const {
  if (!run_) {
    return 0;
  }
  const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
  return assets == nullptr ? 0 : static_cast<int>(assets->potions.capacity());
}

/***************************************************************************
  函数名称：GameSession::DiscardPotion
  功    能：弃牌药水。
  输入参数：slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->DiscardPotion、RefreshCaches。
 ***************************************************************************/
bool GameSession::DiscardPotion(std::size_t slot) {
  if (!run_ || !run_->DiscardPotion(battle::PlayerId{1}, slot)) return false;
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::UsePotionOutsideBattle
  功    能：使用药水外部战斗。
  输入参数：slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->UsePotionOutsideBattle、RefreshCaches。
 ***************************************************************************/
bool GameSession::UsePotionOutsideBattle(std::size_t slot) {
  if (!run_) {
    return false;
  }
  if (!run_->UsePotionOutsideBattle(battle::PlayerId{1}, slot)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::AdvanceStage
  功    能：推进章节。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、cts::content::GenerateStageMap、run_->AdvanceStage。
 ***************************************************************************/
bool GameSession::AdvanceStage() {
  if (!run_) {
    return false;
  }
  const int stage = run_->Rooms().Rooms().Map().stage;
  if (stage >= 4) {
    return false;
  }
  auto next = cts::content::GenerateStageMap(stage + 1, seed_);
  if (!next) {
    return false;
  }
  if (!run_->AdvanceStage(std::move(*next))) {
    return false;
  }
  current_node_ = -1;
  finished_battle_.reset();
  ClearRoomEntry();
  room_transaction_open_ = false;
  event_victory_unsaved_ = false;
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::Camp
  功    能：火堆。
  输入参数：action：选择的火堆操作；target：目标条目的下标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Camp、RefreshCaches。
 ***************************************************************************/
bool GameSession::Camp(cts::content::CampAction action,
                       std::optional<std::size_t> target) {
  if (!run_) {
    return false;
  }
  if (!run_->Camp(battle::PlayerId{1}, action, target)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::Vote
  功    能：投票。
  输入参数：option：选项下标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、run_->Vote。
 ***************************************************************************/
bool GameSession::Vote(std::size_t option) {
  if (!run_ || event_victory_unsaved_ ||
      (IsTutorial() && option != kTutorialEventOption)) {
    return false;
  }
  return run_->Vote(battle::PlayerId{1}, option);
}

/***************************************************************************
  函数名称：GameSession::SettleEvent
  功    能：结算事件。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->SettleEvent、current_event、ArchiveTerminalStatistics。
 ***************************************************************************/
bool GameSession::SettleEvent() {
  if (!run_ || event_victory_unsaved_) {
    return false;
  }
  if (!run_->SettleEvent()) {
    return false;
  }
  if (const auto* event = current_event();
      event && event->phase == cts::content::EventPhase::Defeat)
    ArchiveTerminalStatistics();
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::CompleteTutorialEvent
  功    能：完成教程事件。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsTutorial、HasActiveBattle、current_event。
 ***************************************************************************/
bool GameSession::CompleteTutorialEvent() {
  using namespace cts::content;
  if (!IsTutorial() || !run_ || !room_transaction_open_ || HasActiveBattle() ||
      !current_event() || !CanSaveCompletedRoom() || !run_->Resources().Ready())
    return false;

  const auto* receipt =
      run_->Rooms().Receipt(static_cast<MapNodeId>(current_node_));
  const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
  if (!receipt || !assets || receipt->option != kTutorialEventOption ||
      receipt->changes.size() != 1 ||
      receipt->changes.front().player != battle::PlayerId{1})
    return false;
  const auto& change = receipt->changes.front();
  if (current_node_ == kTutorialRelicNode) {
    if (receipt->id != kTutorialRelicEvent ||
        change.eventRelic != kTutorialRelic ||
        !assets->relics.count(kTutorialRelic))
      return false;
  } else if (current_node_ == kTutorialPotionNode) {
    if (receipt->id != kTutorialPotionEvent ||
        change.request != EventRequest::Potion ||
        assets->potions.held() != std::vector<PotionId>{kTutorialPotion})
      return false;
  } else
    return false;

  room_transaction_open_ = false;
  return true;
}

/***************************************************************************
  函数名称：GameSession::SettleEventWithTargets
  功    能：结算事件带有目标集合。
  输入参数：targets：按选择顺序提供的目标集合；trade_ins：交易ins。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->SettleEvent、current_event、ArchiveTerminalStatistics。
 ***************************************************************************/
bool GameSession::SettleEventWithTargets(
    const cts::content::EventTargets& targets,
    const cts::content::EventRelicTargets& trade_ins) {
  if (!run_ || event_victory_unsaved_) {
    return false;
  }
  if (!run_->SettleEvent(targets, trade_ins)) {
    return false;
  }
  if (const auto* event = current_event();
      event && event->phase == cts::content::EventPhase::Defeat)
    ArchiveTerminalStatistics();
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::current_event
  功    能：取得当前事件。
  输入参数：无。
  返 回 值：事件房间指针，未找到时返回 nullptr。
  说    明：处理过程中调用 run_->Rooms。
 ***************************************************************************/
const cts::content::EventRoom* GameSession::current_event() const {
  if (!run_) {
    return nullptr;
  }
  return run_->Rooms().Current();
}

/***************************************************************************
  函数名称：GameSession::EventCardOffer
  功    能：取得事件牌候选奖励。
  输入参数：group：当前处理的组号。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 run_->Rooms、run_->Resources。
 ***************************************************************************/
std::vector<battle::DeckEntry> GameSession::EventCardOffer(
    std::size_t group) const {
  if (!run_) {
    return {};
  }
  const auto* event = run_->Rooms().Current();
  if (event == nullptr) {
    return {};
  }
  const auto* offer =
      run_->Resources().EventOffer(event->id, battle::PlayerId{1}, group);
  return offer == nullptr ? std::vector<battle::DeckEntry>{} : *offer;
}

/***************************************************************************
  函数名称：GameSession::ChooseEventCard
  功    能：选择事件牌。
  输入参数：group：当前处理的组号；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_->Rooms、run_->ChooseEventCard、RefreshCaches。
 ***************************************************************************/
bool GameSession::ChooseEventCard(std::size_t group,
                                  std::optional<std::size_t> selected) {
  if (!run_) {
    return false;
  }
  const auto* event = run_->Rooms().Current();
  if (event == nullptr) {
    return false;
  }
  if (!run_->ChooseEventCard(event->id, battle::PlayerId{1}, group, selected)) {
    return false;
  }
  RefreshCaches();
  return true;
}

/***************************************************************************
  函数名称：GameSession::NextEventCardGroup
  功    能：取得下一项事件牌分组。
  输入参数：无。
  返 回 值：数量，未取得结果时为空。
  说    明：处理过程中调用 run_->Rooms、EventCardOffer。
 ***************************************************************************/
std::optional<std::size_t> GameSession::NextEventCardGroup() const {
  const auto node = run_ ? run_->Rooms().Rooms().Current() : std::nullopt;
  const auto* receipt = node ? run_->Rooms().Receipt(*node) : nullptr;
  if (receipt != nullptr) {
    for (const auto& change : receipt->changes) {
      if (change.player != battle::PlayerId{1}) continue;
      for (std::size_t group = 0; group < change.cardOffers.size(); ++group) {
        if (!EventCardOffer(group).empty()) return group;
      }
    }
  }
  return std::nullopt;
}

/***************************************************************************
  函数名称：GameSession::HasEventPotionReward
  功    能：检查是否存在事件药水奖励。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 current_event、run_->Resources、assets->potions.pending。
 ***************************************************************************/
bool GameSession::HasEventPotionReward() const {
  if (current_event() == nullptr) return false;
  const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
  if (assets == nullptr) return false;
  if (assets->potions.pending()) return true;
  if (!assets->potions.canGainPotion) return false;
  if (std::any_of(assets->pending.begin(), assets->pending.end(),
                  [](const cts::content::PendingBenefit& reward) {
                    return reward.request == cts::content::EventRequest::Potion;
                  })) {
    return true;
  }
  const auto& rooms = run_->Rooms().Rooms();
  const auto node = rooms.Current();
  const auto room = node ? rooms.Visited(*node) : std::nullopt;
  return !assets->drops.empty() && room &&
         room->outcome == cts::content::QuestionOutcome::NormalBattle;
}

/***************************************************************************
  函数名称：GameSession::CanSaveCompletedRoom
  功    能：判断能否存档完成房间。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 current_event、NextEventCardGroup、HasEventPotionReward。
 ***************************************************************************/
bool GameSession::CanSaveCompletedRoom() const {
  if (const auto* event = current_event()) {
    return event->phase == cts::content::EventPhase::Done &&
           !NextEventCardGroup() && !HasEventPotionReward();
  }
  if (current_node_type() == NodeType::kShop) {
    const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
    return assets != nullptr && !assets->potions.pending() &&
           (!assets->potions.canGainPotion || assets->drops.empty());
  }
  return true;
}

/***************************************************************************
  函数名称：GameSession::current_enemy_lineup
  功    能：取得当前敌人阵容。
  输入参数：无。
  返 回 值：敌人定义编号列表的引用。
  说    明：处理过程中调用 run_->StartedSetup。
 ***************************************************************************/
const std::vector<battle::EnemyDefinitionId>&
GameSession::current_enemy_lineup() const {
  static const std::vector<battle::EnemyDefinitionId> empty;
  // 开战实参已有 BossLineup 的保留槽，也覆盖事件战的特殊阵容。
  return run_ && run_->StartedSetup() ? run_->StartedSetup()->encounter : empty;
}

}  // namespace cocosthespire
