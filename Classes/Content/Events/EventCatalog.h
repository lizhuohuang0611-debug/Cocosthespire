#ifndef COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTCATALOG_H_

#include <array>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 各池按百位分段，新增事件不改变其他池的编号。
enum class EventId {
  T01 = 1,
  T02,
  T03,
  T04,
  T05,
  T06,
  T07,
  T08,
  T09,
  T10,
  T11,
  T12,
  T13,
  T14,
  T15,
  T16,
  T17,
  T18,
  T19,
  T20,
  T21,
  T22,
  T23,
  T24,
  T25,
  T26,
  T27,
  Y01 = 101,
  Y02,
  Y03,
  Y04,
  Y05,
  Y06,
  Y07,
  Y08,
  Z01 = 201,
  Z02,
  Z03,
  Z04,
  Z05,
  Z06,
  Z07,
  Z08,
  D01 = 301,
  D02,
  D03,
  D04,
  D05,
  D06,
  D07,
  D08,
  F01 = 401,
  F02,
  F03,
  F04,
  F05
};

enum class EventDecision { Solo, Together, Vote, Individual };

struct EventInfo {
  EventId id;
  std::string_view name;
  EventDecision decision;
  std::vector<std::string_view> options;
};

const std::vector<EventInfo>& EventCatalog();
const EventInfo* FindEvent(EventId id);
// 下标与事件决策一致：入场 0 登台、1 离开；首胜后 0 收手、1 加赛。
std::array<std::string_view, 2> ArenaOptions(bool rematch);

struct MonsterEncounter;
// 指定战斗的预览与开战共用此查询；普通战斗、阶段不符或无加赛时返回空。
const MonsterEncounter* FindEventEncounter(EventId id, int stage,
                                           bool rematch = false);

struct EventPlayer {
  battle::PlayerId player{};
  int hp = 0;
  int maxHp = 0;
  int gold = 0;
  CardPool character = CardPool::Ironclad;
  std::vector<battle::DeckEntry> deck;
  bool canGainGold = true;
  bool canGainPotion = true;
  bool hasUncommonRelic = false;  // 个人罕见常规遗物池仍有合法候选。
  int eliteWins = 0;
  bool canAddCard = true;  // T21 要求可向永久牌组加入卡牌。
  bool hasCommonRelic = false;
  std::set<battle::RelicDefinitionId>
      tradeableRelics;  // 房主按本人的真实持有清单筛选。
};

inline constexpr int kCommonTradePrice = 65, kUncommonTradePrice = 110,
                     kPactCost = 6;
// 个人交易的最后一项固定为免费离开，不作为入池资格。
bool CanTrade(EventId id, std::size_t option, const EventPlayer& player,
              bool duo);
// 不合格的牌或无法收款时返回 0。
int EventSalePrice(const EventPlayer& player, const battle::DeckEntry& entry,
                   bool duo);

// 只检查设计稿中的入池条件，不因分支尚未实现或某个选项不可选而排除事件。
bool EligibleEvent(EventId id, int stage, int floor,
                   const std::vector<EventPlayer>& players);
std::vector<EventId> EventCandidates(int stage, int floor,
                                     const std::vector<EventPlayer>& players,
                                     const std::set<EventId>& seen);
bool CanRemoveEventCard(const battle::DeckEntry& entry);
bool CanUpgradeEventCard(const battle::DeckEntry& entry);

// 界面只读查询：当前选项需要玩家挑哪些永久牌组下标，或是否需要交出一件遗物。
// 不代玩家选择，也不产生随机结果；实际结算仍由 EventRun/AdventureResources 校验。
enum class EventDeckTargetMode { None, Required, Optional };
struct EventTargetRule {
  EventDeckTargetMode deck = EventDeckTargetMode::None;
  int minCount = 0;
  int maxCount = 0;
  bool relicTrade = false;
};
EventTargetRule EventTargetRuleFor(EventId id, std::size_t option,
                                   std::uint32_t victoryRound,
                                   const EventPlayer& player, bool duo);
std::vector<std::size_t> LegalEventDeckTargets(EventId id, std::size_t option,
                                               std::uint32_t victoryRound,
                                               const EventPlayer& player,
                                               bool duo);

struct EventRelicInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  EventId source;
};

const std::array<EventRelicInfo, 9>& EventRelics();
const EventRelicInfo* FindEventRelic(battle::RelicDefinitionId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTCATALOG_H_
