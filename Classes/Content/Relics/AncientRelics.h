/***************************************************************************
  文件名称：AncientRelics.h
  功    能：声明用于组织先古遗物候选、预览和选择确认的接口和数据类型。
  调用关系：RelicInfo、RelicPool、AncientPlayableTests 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 AncientRelics.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 局外设计身份，不向战斗注册表发布空钩子。
namespace ancient {
inline constexpr battle::RelicDefinitionId A01{1101}, A02{1102}, A03{1103},
    A04{1104}, A05{1105}, A06{1106}, A07{1107}, A08{1108}, B01{1201}, B02{1202},
    B03{1203}, B04{1204}, B05{1205}, B06{1206}, B07{1207}, B08{1208}, C01{1301},
    C02{1302}, C03{1303}, C04{1304}, C05{1305}, C06{1306}, C07{1307}, C08{1308};
}  // namespace ancient

/***************************************************************************
  类型名称：AncientInfo
  功    能：保存先古遗物信息相关的编号、名称、效果。
  说    明：通过 HasCost 提供相关操作。
 ***************************************************************************/
struct AncientInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  std::string_view effect;
  int hpCost = 0;
  int maxHpCost = 0;
  std::size_t starterCount = 0;  // 需要手动指定的初始牌实例数。
  /***************************************************************************
    函数名称：HasCost
    功    能：检查是否存在费用。
    输入参数：无。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：以 hpCost != 0 || maxHpCost != 0 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool HasCost() const { return hpCost != 0 || maxHpCost != 0; }
};

/***************************************************************************
  类型名称：AncientPool
  功    能：为先古遗物候选池定义类型别名。
  说    明：对应 std::array<AncientInfo, 8>，用于游戏内容中的先古遗物候选池。
 ***************************************************************************/
using AncientPool = std::array<AncientInfo, 8>;
/***************************************************************************
  函数名称：AncientPools
  功    能：取得先古遗物候选池。
  输入参数：无。
  返 回 值：array先古遗物候选池3的引用。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
const std::array<AncientPool, 3>& AncientPools();  // A、B、C，按编号排序。

// 由调用方提供当前玩家尚未见过的通用及本角色常规遗物，不含专属来源和占位物。
/***************************************************************************
  类型名称：RegularRelicCandidate
  功    能：保存常规遗物候选相关的编号、稀有度。
  说    明：包含 id、rarity 字段。
 ***************************************************************************/
struct RegularRelicCandidate {
  battle::RelicDefinitionId id;
  Rarity rarity;
};

/***************************************************************************
  类型名称：AncientPreview
  功    能：保存先古遗物预览相关的候选、gifts、分组。
  说    明：通过 CanSkipGroups 提供相关操作。
 ***************************************************************************/
struct AncientPreview {
  std::array<AncientInfo, 3> candidates;
  // 以下只属于 A 项。Draw 保留设计目录；DrawPlayable 保证展示的形态可执行。
  std::vector<battle::DeckEntry> gifts;
  std::vector<std::array<battle::DeckEntry, 3>> groups;
  std::optional<battle::RelicDefinitionId>
      shownRelic;  // A02 首次展示即由外部移出，与确认无关。
  /***************************************************************************
    函数名称：CanSkipGroups
    功    能：判断能否跳过分组。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：由 AncientPreview 提供，使用当前实例的状态。
   ***************************************************************************/
  bool CanSkipGroups() const {
    return candidates[0].id == ancient::A01 || candidates[0].id == ancient::A05;
  }
};

/***************************************************************************
  类型名称：AncientChoice
  功    能：保存先古遗物选择相关的编号、初始牌、picks。
  说    明：包含 id、starters、picks 字段。
 ***************************************************************************/
struct AncientChoice {
  battle::RelicDefinitionId id;
  std::vector<std::size_t> starters{};  // StarterDeck 原始下标；B05 先删后变。
  std::vector<std::optional<std::size_t>>
      picks{};  // 每组一个下标；仅 A01、A05 可用 nullopt 跳过。
};

/***************************************************************************
  类型名称：AncientResult
  功    能：汇总先古遗物的处理结果。
  说    明：通过 HasPlayableDeck 提供相关操作。
 ***************************************************************************/
struct AncientResult {
  battle::RelicDefinitionId id;
  std::vector<battle::DeckEntry> deck;
  int hp;
  int maxHp;
  int goldBonus = 0;
  int extraPotionSlots = 0;
  std::optional<Rarity>
      potionRequest{};  // 仅请求品质；种类、满栏处理由外部负责。
  std::optional<battle::RelicDefinitionId> gainedRelic{};
  // 即使最终选择了 B 或 C，A02 已展示的常规遗物也要从本人的后续池移出。
  std::optional<battle::RelicDefinitionId> shownRelic{};
  /***************************************************************************
    函数名称：HasPlayableDeck
    功    能：检查是否存在可执行牌组。
    输入参数：无。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 AncientResult 当前保存的数据。
   ***************************************************************************/
  bool HasPlayableDeck() const;  // 只检查卡牌形态，不代表整场战斗已可装配。
};

// 每位玩家独立保存一份。仅计算结果值，不改永久记录、战斗或随机源以外的外部状态。
/***************************************************************************
  类型名称：AncientOffer
  功    能：保存先古遗物候选奖励相关的角色、联机、可执行。
  说    明：通过 operator=、DrawPlayable、Draw 提供相关操作。
 ***************************************************************************/
class AncientOffer {
 public:
  /***************************************************************************
    函数名称：AncientOffer
    功    能：初始化 AncientOffer 对象。
    输入参数：未命名参数：先古遗物候选奖励对象。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  AncientOffer(AncientOffer&&) = default;
  /***************************************************************************
    函数名称：operator=
    功    能：将右侧对象的状态赋给当前对象。
    输入参数：未命名参数：先古遗物候选奖励对象。
    返 回 值：当前对象的引用。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  AncientOffer& operator=(AncientOffer&&) = default;
  // 正式开局要求初始牌组可执行，先按原序排除无法兑现的选项再抽取。
  // A02 按本人角色从已接入的常规池预览；成功确认的牌组保证 HasPlayableDeck()。
  /***************************************************************************
    函数名称：DrawPlayable
    功    能：抽牌可执行。
    输入参数：character：角色定义编号；multiplayer：是否为联机模式；random：用于候选抽取的随机源。
    返 回 值：先古遗物候选奖励，未取得结果时为空。
    说    明：由 AncientOffer 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static std::optional<AncientOffer> DrawPlayable(
      CardPool character, bool multiplayer, battle::DecisionRandom& random);
  // 显式注入候选供设计预览或已有池使用；A02 空池不重抽、不补占位。
  /***************************************************************************
    函数名称：Draw
    功    能：抽取先古遗物及关联候选。
    输入参数：character：角色定义编号；multiplayer：是否为联机模式；random：用于候选抽取的随机源；
              regular：常规候选，默认为 {}。
    返 回 值：先古选择预览，无法生成时为空。
    说    明：结合角色、联机模式和常规遗物候选进行抽取。
   ***************************************************************************/
  static std::optional<AncientOffer> Draw(
      CardPool character, bool multiplayer, battle::DecisionRandom& random,
      const std::vector<RegularRelicCandidate>& regular = {});
  /***************************************************************************
    函数名称：preview
    功    能：计算先古遗物预览中的读取预览。
    输入参数：无。
    返 回 值：先古遗物预览的引用。
    说    明：直接访问成员 preview_。
   ***************************************************************************/
  const AncientPreview& preview() const { return preview_; }
  /***************************************************************************
    函数名称：starters
    功    能：读取初始牌。
    输入参数：无。
    返 回 值：牌组条目列表的引用。
    说    明：直接访问成员 starters_。
   ***************************************************************************/
  const std::vector<battle::DeckEntry>& starters() const { return starters_; }
  // 确认预检不掷骰；非候选、参数错误、代价致死或已确认均拒绝。
  /***************************************************************************
    函数名称：CanConfirm
    功    能：判断能否确认。
    输入参数：choice：本次选择；hp：当前生命值；maxHp：生命上限。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 AncientOffer 当前保存的数据。
   ***************************************************************************/
  bool CanConfirm(const AncientChoice& choice, int hp, int maxHp) const;
  // 成功一次后仍可查看原预览。
  /***************************************************************************
    函数名称：Confirm
    功    能：根据预览确认先古遗物选择。
    输入参数：choice：本次选择；hp：当前生命值；maxHp：生命上限；random：用于候选抽取的随机源。
    返 回 值：可应用的选择结果，条件不符时为空。
    说    明：按选择内容、生命值及上限校验代价。
   ***************************************************************************/
  std::optional<AncientResult> Confirm(const AncientChoice& choice, int hp,
                                       int maxHp,
                                       battle::DecisionRandom& random);

 private:
  /***************************************************************************
    函数名称：AncientOffer
    功    能：初始化 AncientOffer 对象，接收角色、联机、可执行。
    输入参数：character：角色定义编号；multiplayer：是否为联机模式；playable：是否具有可执行定义。
    返 回 值：无。
    说    明：由 AncientOffer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  AncientOffer(CardPool character, bool multiplayer, bool playable);
  /***************************************************************************
    函数名称：Prepare
    功    能：准备。
    输入参数：random：用于候选抽取的随机源；regular：常规候选。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 AncientOffer 当前保存的数据。
   ***************************************************************************/
  bool Prepare(battle::DecisionRandom& random,
               const std::vector<RegularRelicCandidate>& regular);
  CardPool character_;
  bool multiplayer_;
  bool playable_;
  std::vector<battle::DeckEntry> starters_;
  AncientPreview preview_{};
};

// 由外部在对应节点结算一次；事件内的普通战斗同样传 NormalVictory。
/***************************************************************************
  类型名称：AncientEvent
  功    能：区分先古遗物事件的取值。
  说    明：取值包括 NormalVictory、EliteVictory、StageBossVictory、FinalBossVictory、RegularChest 等。
 ***************************************************************************/
enum class AncientEvent {
  NormalVictory,
  EliteVictory,
  StageBossVictory,
  FinalBossVictory,
  RegularChest,
  Rest,
  Other
};
/***************************************************************************
  类型名称：AncientBonus
  功    能：保存先古遗物加成相关的金币、最大生命值。
  说    明：包含 gold、maxHp 字段。
 ***************************************************************************/
struct AncientBonus {
  int gold = 0;
  int maxHp = 0;
};
/***************************************************************************
  函数名称：AncientEventBonus
  功    能：取得先古遗物事件加成。
  输入参数：id：遗物定义编号；event：当前事件。
  返 回 值：先古遗物加成。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
AncientBonus AncientEventBonus(battle::RelicDefinitionId id,
                               AncientEvent event);
/***************************************************************************
  函数名称：AncientRemovalPrice
  功    能：取得先古遗物移除价格。
  输入参数：id：遗物定义编号；priorPurchases：prior购买。
  返 回 值：数值，未取得结果时为空。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
std::optional<int> AncientRemovalPrice(battle::RelicDefinitionId id,
                                       int priorPurchases);
/***************************************************************************
  函数名称：AncientMapPotion
  功    能：取得先古遗物地图药水。
  输入参数：id：遗物定义编号；mapNumber：地图编号；firstEntry：是否首个条目。
  返 回 值：稀有度，未取得结果时为空。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
std::optional<Rarity> AncientMapPotion(battle::RelicDefinitionId id,
                                       int mapNumber, bool firstEntry);

// 仅 C03 开启常规宝箱时调用。两件展示后均移出、至多领一件由调用方处理。
// 缺品质时按剩余权重抽取，常规池全部耗尽时用可重复的占位遗物。
/***************************************************************************
  函数名称：DrawC03Chest
  功    能：抽牌C03宝箱。
  输入参数：regular：常规候选；random：用于候选抽取的随机源。
  返 回 值：array遗物定义编号2，未取得结果时为空。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
std::optional<std::array<battle::RelicDefinitionId, 2>> DrawC03Chest(
    const std::vector<RegularRelicCandidate>& regular,
    battle::DecisionRandom& random);

/***************************************************************************
  类型名称：AncientCardReward
  功    能：保存先古遗物牌奖励相关的卡牌、待处理处理跳过、待处理处理取出。
  说    明：包含 cards、pendingOnSkip、pendingOnTake 字段。
 ***************************************************************************/
struct AncientCardReward {
  std::vector<battle::DeckEntry> cards;
  bool pendingOnSkip;
  bool pendingOnTake;
};
// 接收已按正常品质生成的候选。调用方按领取/跳过结果保留对应的个人标记。
/***************************************************************************
  函数名称：PrepareAncientReward
  功    能：准备先古遗物奖励。
  输入参数：id：遗物定义编号；event：当前事件；pending：是否当前等待的选择请求；cards：参与处理的卡牌集合。
  返 回 值：先古遗物牌奖励。
  说    明：用于游戏内容中的组织先古遗物候选、预览和选择确认。
 ***************************************************************************/
AncientCardReward PrepareAncientReward(battle::RelicDefinitionId id,
                                       AncientEvent event, bool pending,
                                       std::vector<battle::DeckEntry> cards);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_
