/***************************************************************************
  文件名称：RelicPool.h
  功    能：声明用于根据已展示记录和房间条件筛选遗物候选的接口和数据类型。
  调用关系：AdventureResources、AdventureSave、EventCatalog 引用本文件的声明，
            主要使用 AncientRelics、RelicCatalog 中的声明。
  说    明：具体实现位于 RelicPool.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_

#include <set>
#include <vector>

#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/RelicCatalog.h"

namespace cts::content {

/***************************************************************************
  类型名称：RelicSet
  功    能：为遗物集合定义类型别名。
  说    明：对应 std::set<battle::RelicDefinitionId>，用于游戏内容中的遗物集合。
 ***************************************************************************/
using RelicSet = std::set<battle::RelicDefinitionId>;
/***************************************************************************
  类型名称：RelicRoom
  功    能：区分遗物房间的取值。
  说    明：取值包括 Elite、Chest、Shop、UncommonEvent、CommonEvent。
 ***************************************************************************/
enum class RelicRoom { Elite, Chest, Shop, UncommonEvent, CommonEvent };

// 只允许交出移除后不需要回滚一次性收益、栏位或独立计数的常规遗物。
/***************************************************************************
  函数名称：CanTradeInRelic
  功    能：判断能否交易中的遗物。
  输入参数：id：遗物定义编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的根据已展示记录和房间条件筛选遗物候选。
 ***************************************************************************/
bool CanTradeInRelic(battle::RelicDefinitionId id);

// 目录用于预览/平衡核对，正式冒险只从已实现效果的子集中抽取。
/***************************************************************************
  类型名称：RelicScope
  功    能：区分遗物范围的取值。
  说    明：取值包括 Playable、Design。
 ***************************************************************************/
enum class RelicScope { Playable, Design };
/***************************************************************************
  类型名称：RelicContext
  功    能：保存遗物上下文相关的角色、章节、后续精英。
  说    明：包含 character、stage、futureElite、futureCamp、futureShop 等字段。
 ***************************************************************************/
struct RelicContext {
  CardPool character;
  const std::vector<battle::DeckEntry>& deck;
  const RelicSet& owned;
  int stage = 1;
  bool futureElite = true;
  bool futureCamp = true;
  bool futureShop = true;
  bool canGainGold = true;
  bool canGainPotion = true;
  bool spentInShop = false;
};

/***************************************************************************
  类型名称：RelicSlot
  功    能：保存遗物槽位相关的编号、价格、taken。
  说    明：通过 Price 提供相关操作。
 ***************************************************************************/
struct RelicSlot {
  battle::RelicDefinitionId id;
  int price = 0;  // 未打折的锁定价；非商店为 0。
  bool taken = false;
  /***************************************************************************
    函数名称：Price
    功    能：计算遗物的交易价格。
    输入参数：membership：是否归属。
    返 回 值：价格。
    说    明：查询 RelicSlot 当前保存的数据。
   ***************************************************************************/
  int Price(bool membership) const;
};
/***************************************************************************
  类型名称：RelicOffer
  功    能：保存遗物奖励候选相关的房间、槽位、关闭。
  说    明：包含 room、slots、closed 字段。
 ***************************************************************************/
struct RelicOffer {
  RelicRoom room;
  std::vector<RelicSlot> slots;
  bool closed = false;
};

/***************************************************************************
  函数名称：HasRelicEffect
  功    能：检查是否存在遗物效果。
  输入参数：id：遗物定义编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于游戏内容中的根据已展示记录和房间条件筛选遗物候选。
 ***************************************************************************/
bool HasRelicEffect(battle::RelicDefinitionId id);
/***************************************************************************
  函数名称：CanCopyRelicDeckCard
  功    能：判断能否复制遗物牌组牌。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的根据已展示记录和房间条件筛选遗物候选。
 ***************************************************************************/
bool CanCopyRelicDeckCard(const battle::DeckEntry& entry);
/***************************************************************************
  函数名称：ShopPrice
  功    能：取得商店价格。
  输入参数：price：价格；membership：是否归属；halfPriceCard：是否half价格牌，
            默认为 false。
  返 回 值：商店价格。
  说    明：用于游戏内容中的根据已展示记录和房间条件筛选遗物候选。
 ***************************************************************************/
int ShopPrice(int price, bool membership, bool halfPriceCard = false);

// 每人每局独立保存。展示即移出，持有及生效由 AdventureResources 在确认后处理。
/***************************************************************************
  类型名称：RelicPool
  功    能：根据已展示记录和房间条件筛选遗物候选。
  说    明：通过 Seen、MarkShown、Candidates 提供相关操作。
 ***************************************************************************/
class RelicPool {
 public:
  friend struct SaveLoadAccess;
  /***************************************************************************
    函数名称：Seen
    功    能：已见过。
    输入参数：id：遗物定义编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 seen_.count(id) != 0 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Seen(battle::RelicDefinitionId id) const { return seen_.count(id) != 0; }
  /***************************************************************************
    函数名称：MarkShown
    功    能：标记已显示。
    输入参数：id：遗物定义编号。
    返 回 值：无。
    说    明：由 RelicPool 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void MarkShown(battle::RelicDefinitionId id);
  /***************************************************************************
    函数名称：Candidates
    功    能：筛选当前条件下可用的候选项。
    输入参数：context：本次操作的上下文；source：操作来源；scope：范围，
              默认为 RelicScope::Playable。
    返 回 值：常规遗物候选列表。
    说    明：查询 RelicPool 当前保存的数据。
   ***************************************************************************/
  std::vector<RegularRelicCandidate> Candidates(
      const RelicContext& context, RelicSource source,
      RelicScope scope = RelicScope::Playable) const;
  /***************************************************************************
    函数名称：HasUncommon
    功    能：检查是否存在罕见。
    输入参数：context：本次操作的上下文。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 RelicPool 当前保存的数据。
   ***************************************************************************/
  bool HasUncommon(const RelicContext& context) const;
  /***************************************************************************
    函数名称：Draw
    功    能：按房间来源和候选范围抽取遗物。
    输入参数：room：房间标识；context：本次操作的上下文；random：用于候选抽取的随机源；scope：范围，
              默认为 RelicScope::Playable。
    返 回 值：遗物候选，无法生成时为空。
    说    明：依据房间和玩家资源过滤可用遗物。
   ***************************************************************************/
  std::optional<RelicOffer> Draw(RelicRoom room, const RelicContext& context,
                                 battle::DecisionRandom& random,
                                 RelicScope scope = RelicScope::Playable);

 private:
  RelicSet seen_;
};

// 对同一批候选逐件无放回抽取。某品质为空时只按剩余品质的原权重归一。
/***************************************************************************
  函数名称：DrawRegularRelic
  功    能：抽牌常规遗物。
  输入参数：room：房间标识；candidates：候选；random：用于候选抽取的随机源。
  返 回 值：遗物定义编号，未取得结果时为空。
  说    明：用于游戏内容中的根据已展示记录和房间条件筛选遗物候选。
 ***************************************************************************/
std::optional<battle::RelicDefinitionId> DrawRegularRelic(
    RelicRoom room, const std::vector<RegularRelicCandidate>& candidates,
    battle::DecisionRandom& random);

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_
