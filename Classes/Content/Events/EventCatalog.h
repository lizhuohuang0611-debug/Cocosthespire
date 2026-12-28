/***************************************************************************
  文件名称：EventCatalog.h
  功    能：维护事件选项、出现条件和目标限制。
  调用关系：RelicInfo、TutorialScenario、EventRun 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 EventCatalog.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：EventId
  功    能：区分事件编号的取值。
  说    明：取值包括 T01、T02、T03、T04、T05 等。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：EventDecision
  功    能：区分事件决策的取值。
  说    明：取值包括 Solo、Together、Vote、Individual。
 ***************************************************************************/
enum class EventDecision { Solo, Together, Vote, Individual };

/***************************************************************************
  类型名称：EventInfo
  功    能：保存事件信息相关的编号、名称、决策。
  说    明：包含 id、name、decision、options 字段。
 ***************************************************************************/
struct EventInfo {
  EventId id;
  std::string_view name;
  EventDecision decision;
  std::vector<std::string_view> options;
};

/***************************************************************************
  函数名称：EventCatalog
  功    能：取得事件目录。
  输入参数：无。
  返 回 值：事件信息列表的引用。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const std::vector<EventInfo>& EventCatalog();
/***************************************************************************
  函数名称：FindEvent
  功    能：计算事件信息中的查找事件。
  输入参数：id：事件编号。
  返 回 值：事件信息指针。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const EventInfo* FindEvent(EventId id);
// 下标与事件决策一致：入场 0 登台、1 离开；首胜后 0 收手、1 加赛。
/***************************************************************************
  函数名称：ArenaOptions
  功    能：取得竞技场选项。
  输入参数：rematch：是否重赛。
  返 回 值：array字符串视图2。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
std::array<std::string_view, 2> ArenaOptions(bool rematch);

struct MonsterEncounter;
// 指定战斗的预览与开战共用此查询；普通战斗、阶段不符或无加赛时返回空。
/***************************************************************************
  函数名称：FindEventEncounter
  功    能：查找事件遭遇。
  输入参数：id：事件编号；stage：当前章节；rematch：是否重赛，默认为 false。
  返 回 值：怪物遭遇指针。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const MonsterEncounter* FindEventEncounter(EventId id, int stage,
                                           bool rematch = false);

/***************************************************************************
  类型名称：EventPlayer
  功    能：保存玩家冒险数据相关的玩家、生命值、最大生命值。
  说    明：包含 player、hp、maxHp、gold、character 等字段。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：CanTrade
  功    能：判断能否交易。
  输入参数：id：事件编号；option：选项下标；player：玩家冒险数据；duo：是否双人。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool CanTrade(EventId id, std::size_t option, const EventPlayer& player,
              bool duo);
// 不合格的牌或无法收款时返回 0。
/***************************************************************************
  函数名称：EventSalePrice
  功    能：取得事件出售价格。
  输入参数：player：玩家冒险数据；entry：当前记录；duo：是否双人。
  返 回 值：事件出售价格。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
int EventSalePrice(const EventPlayer& player, const battle::DeckEntry& entry,
                   bool duo);

// 只检查设计稿中的入池条件，不因分支尚未实现或某个选项不可选而排除事件。
/***************************************************************************
  函数名称：EligibleEvent
  功    能：符合条件事件。
  输入参数：id：事件编号；stage：当前章节；floor：地图楼层；players：参与本局的玩家列表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool EligibleEvent(EventId id, int stage, int floor,
                   const std::vector<EventPlayer>& players);
/***************************************************************************
  函数名称：EventCandidates
  功    能：取得事件候选。
  输入参数：stage：当前章节；floor：地图楼层；players：参与本局的玩家列表；seen：已见过的条目。
  返 回 值：事件编号列表。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
std::vector<EventId> EventCandidates(int stage, int floor,
                                     const std::vector<EventPlayer>& players,
                                     const std::set<EventId>& seen);
/***************************************************************************
  函数名称：CanRemoveEventCard
  功    能：判断能否移除事件牌。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool CanRemoveEventCard(const battle::DeckEntry& entry);
/***************************************************************************
  函数名称：CanUpgradeEventCard
  功    能：判断能否升级事件牌。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool CanUpgradeEventCard(const battle::DeckEntry& entry);

// 界面只读查询：当前选项需要玩家挑哪些永久牌组下标，或是否需要交出一件遗物。
// 不代玩家选择，也不产生随机结果；实际结算仍由 EventRun/AdventureResources 校验。
/***************************************************************************
  类型名称：EventDeckTargetMode
  功    能：区分事件牌组目标模式的取值。
  说    明：取值包括 None、Required、Optional。
 ***************************************************************************/
enum class EventDeckTargetMode { None, Required, Optional };
/***************************************************************************
  类型名称：EventTargetRule
  功    能：保存事件目标规则相关的牌组、最小数量、最大数量。
  说    明：包含 deck、minCount、maxCount、relicTrade 字段。
 ***************************************************************************/
struct EventTargetRule {
  EventDeckTargetMode deck = EventDeckTargetMode::None;
  int minCount = 0;
  int maxCount = 0;
  bool relicTrade = false;
};
/***************************************************************************
  函数名称：EventTargetRuleFor
  功    能：取得事件目标规则对应。
  输入参数：id：事件编号；option：选项下标；victoryRound：胜利轮次；player：玩家冒险数据；
            duo：是否双人。
  返 回 值：事件目标规则。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
EventTargetRule EventTargetRuleFor(EventId id, std::size_t option,
                                   std::uint32_t victoryRound,
                                   const EventPlayer& player, bool duo);
/***************************************************************************
  函数名称：LegalEventDeckTargets
  功    能：取得合法事件牌组目标集合。
  输入参数：id：事件编号；option：选项下标；victoryRound：胜利轮次；player：玩家冒险数据；
            duo：是否双人。
  返 回 值：数量列表。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
std::vector<std::size_t> LegalEventDeckTargets(EventId id, std::size_t option,
                                               std::uint32_t victoryRound,
                                               const EventPlayer& player,
                                               bool duo);

/***************************************************************************
  类型名称：EventRelicInfo
  功    能：保存事件遗物信息相关的编号、名称、来源。
  说    明：包含 id、name、source 字段。
 ***************************************************************************/
struct EventRelicInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  EventId source;
};

/***************************************************************************
  函数名称：EventRelics
  功    能：取得事件遗物。
  输入参数：无。
  返 回 值：array事件遗物信息9的引用。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const std::array<EventRelicInfo, 9>& EventRelics();
/***************************************************************************
  函数名称：FindEventRelic
  功    能：查找事件遗物。
  输入参数：id：遗物定义编号。
  返 回 值：事件遗物信息指针。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const EventRelicInfo* FindEventRelic(battle::RelicDefinitionId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_EVENTS_EVENTCATALOG_H_
