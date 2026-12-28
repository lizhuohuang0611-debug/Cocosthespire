/***************************************************************************
  文件名称：BossRewards.h
  功    能：声明用于组织首领遗物奖励和牌组调整选项的接口和数据类型。
  调用关系：RelicInfo、AdventureContent、AdventureResources 引用本文件的声明，
            主要使用 CardCatalog、StageBoss 中的声明。
  说    明：具体实现位于 BossRewards.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/StageBoss.h"

namespace cts::content {

/***************************************************************************
  函数名称：BossRelicId
  功    能：取得首领遗物编号。
  输入参数：boss：当前首领；slot：目标槽位的索引。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
constexpr battle::RelicDefinitionId BossRelicId(StageBoss boss,
                                                std::uint8_t slot) {
  return battle::RelicDefinitionId{
      2000u + static_cast<std::uint32_t>(boss) * 10u + slot};
}

/***************************************************************************
  函数名称：GeneralBossRelicId
  功    能：取得通用首领遗物编号。
  输入参数：number：池内编号。
  返 回 值：遗物定义编号。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
constexpr battle::RelicDefinitionId GeneralBossRelicId(std::uint8_t number) {
  return battle::RelicDefinitionId{3000u + number};
}

// 按展示顺序分栏。设计目录不向战斗核心发布 RelicDefinition。
/***************************************************************************
  类型名称：BossRelicPool
  功    能：区分首领遗物候选池的取值。
  说    明：取值包括 Costly、Free、Exclusive。
 ***************************************************************************/
enum class BossRelicPool { Costly, Free, Exclusive };
/***************************************************************************
  类型名称：BossRelicInfo
  功    能：保存首领遗物信息相关的编号、名称、候选池。
  说    明：包含 id、name、pool、boss 字段。
 ***************************************************************************/
struct BossRelicInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  BossRelicPool pool;
  std::optional<StageBoss> boss;
};
/***************************************************************************
  函数名称：BossRelicCatalog
  功    能：取得首领遗物目录。
  输入参数：无。
  返 回 值：array首领遗物信息36的引用。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
const std::array<BossRelicInfo, 36>& BossRelicCatalog();
/***************************************************************************
  函数名称：FindBossRelicInfo
  功    能：查找首领遗物信息。
  输入参数：id：遗物定义编号。
  返 回 值：首领遗物信息指针。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
const BossRelicInfo* FindBossRelicInfo(battle::RelicDefinitionId id);

/***************************************************************************
  类型名称：BossRewardPreview
  功    能：保存首领奖励预览相关的金币、稀有牌选择、能否跳过牌。
  说    明：包含 gold、rareCardChoices、canSkipCard、healToFull 字段。
 ***************************************************************************/
struct BossRewardPreview {
  int gold = 50;
  int rareCardChoices = 3;
  bool canSkipCard = true;
  bool healToFull = true;
};

/***************************************************************************
  类型名称：BossCardOffer
  功    能：保存首领牌候选奖励相关的首领、选择、结算完成。
  说    明：包含 boss、choices、resolved、selected 字段。
 ***************************************************************************/
struct BossCardOffer {
  StageBoss boss;
  std::vector<battle::DeckEntry> choices;
  bool resolved = false;
  std::optional<std::size_t> selected;  // 已结算但未选择即为跳过。
};

/***************************************************************************
  类型名称：BossStampTarget
  功    能：保存首领状态标记目标相关的索引、原始。
  说    明：包含 index、original 字段。
 ***************************************************************************/
struct BossStampTarget {
  std::size_t index;
  battle::DeckEntry original;
};

/***************************************************************************
  类型名称：BossRelicOffer
  功    能：保存首领遗物候选相关的首领、遗物、状态标记目标集合。
  说    明：通过 ValidStampSlots 提供相关操作。
 ***************************************************************************/
struct BossRelicOffer {
  StageBoss boss;
  std::array<battle::RelicDefinitionId, 3> relics;  // 有代价、无代价、本场专属
  std::vector<battle::CardDefinitionId> stampTargets;  // 存档中的已发定义白名单
  std::optional<battle::RelicDefinitionId> selected;
  // 当前会话的原始下标及形态。读档后从首领奖励锁定的永久牌组重建。
  std::optional<std::vector<BossStampTarget>> stampSlots;

  /***************************************************************************
    函数名称：ValidStampSlots
    功    能：检查状态标记槽位是否合法。
    输入参数：deck：玩家永久牌组。
    返 回 值：数量列表。
    说    明：查询 BossRelicOffer 当前保存的数据。
   ***************************************************************************/
  std::vector<std::size_t> ValidStampSlots(
      const std::vector<battle::DeckEntry>& deck) const;
};

// 原牌和新增副本共享的最终形态；非法或无法升级的牌返回空。
/***************************************************************************
  函数名称：BossStampForm
  功    能：取得首领状态标记卡牌形态。
  输入参数：entry：当前记录。
  返 回 值：牌组条目，未取得结果时为空。
  说    明：用于游戏内容中的组织首领遗物奖励和牌组调整选项。
 ***************************************************************************/
std::optional<battle::DeckEntry> BossStampForm(battle::DeckEntry entry);

/***************************************************************************
  类型名称：BossRelicChoice
  功    能：保存首领遗物选择相关的遗物、升级复制。
  说    明：包含 relic、upgradedCopy 字段。
 ***************************************************************************/
struct BossRelicChoice {
  battle::RelicDefinitionId relic;
  std::optional<battle::DeckEntry>
      upgradedCopy;  // 印章将此形态写回原牌，并另加一张
};

// 每局每位玩家各持一份记录并传入自己的奖励随机流。不改写牌组、生命或金币。
/***************************************************************************
  类型名称：BossRewards
  功    能：组织首领遗物奖励和牌组调整选项。
  说    明：通过 Preview、OpenCards、ResolveCards 提供相关操作。
 ***************************************************************************/
class BossRewards {
 public:
  friend struct SaveLoadAccess;
  // 先预览阶段基础奖励，选取或跳过稀有牌后再用最新永久牌组打开遗物栏。
  /***************************************************************************
    函数名称：Preview
    功    能：查询首领奖励的预览信息。
    输入参数：boss：当前首领。
    返 回 值：首领奖励预览，未取得结果时为空。
    说    明：查询 BossRewards 当前保存的数据。
   ***************************************************************************/
  std::optional<BossRewardPreview> Preview(StageBoss boss) const;
  // 完整设计池预览，不代表每张牌均已发布。P5B 实机选牌由 AdventureContent
  // 缓存并写回，成功后直接用最新永久牌组调用 Open，不再重复生成本组预览。
  /***************************************************************************
    函数名称：OpenCards
    功    能：计算首领牌候选奖励中的打开卡牌。
    输入参数：boss：当前首领；character：角色定义编号；multiplayer：是否为联机模式；
              random：用于候选抽取的随机源。
    返 回 值：首领牌候选奖励指针。
    说    明：由 BossRewards 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  const BossCardOffer* OpenCards(StageBoss boss, CardPool character,
                                 bool multiplayer,
                                 battle::DecisionRandom& random);
  // 仅确认预览记录；Pending 拒绝且不锁定，nullopt 跳过。此接口不负责永久写回。
  /***************************************************************************
    函数名称：ResolveCards
    功    能：结算卡牌。
    输入参数：boss：当前首领；index：目标索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 BossRewards 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ResolveCards(StageBoss boss, std::optional<std::size_t> index);
  // 若稀有选牌由外部完成，可直接 Open；本模块已生成候选时必须先 ResolveCards。
  // unavailable 供上层排除其他已确定无法生效的条目。缺栏则不抽、不留记录。
  /***************************************************************************
    函数名称：Open
    功    能：为当前首领战生成遗物候选。
    输入参数：boss：当前首领；deck：玩家永久牌组；random：用于候选抽取的随机源；unavailable：不可用，
              默认为 {}。
    返 回 值：借用奖励候选指针，无法开放时返回 nullptr。
    说    明：根据首领、牌组及不可用遗物限制生成选项。
   ***************************************************************************/
  const BossRelicOffer* Open(
      StageBoss boss, const std::vector<battle::DeckEntry>& deck,
      battle::DecisionRandom& random,
      const std::vector<battle::RelicDefinitionId>& unavailable = {});
  /***************************************************************************
    函数名称：HasSeen
    功    能：检查是否存在已见过。
    输入参数：id：遗物定义编号。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：查询 BossRewards 当前保存的数据。
   ***************************************************************************/
  bool HasSeen(battle::RelicDefinitionId id) const;
  /***************************************************************************
    函数名称：Issued
    功    能：取得已发放。
    输入参数：boss：当前首领。
    返 回 值：首领遗物候选指针。
    说    明：查询 BossRewards 当前保存的数据。
   ***************************************************************************/
  const BossRelicOffer* Issued(StageBoss boss) const;
  // 仅首次合法确认返回结果。印章必须指定已发布的永久牌组下标及当前牌组。
  /***************************************************************************
    函数名称：Choose
    功    能：确认首领遗物及目标牌。
    输入参数：boss：当前首领；relic：遗物；deck：玩家永久牌组，默认为 {}；
              stampTarget：状态标记目标，默认为 std::nullopt。
    返 回 值：选择结果，选项无效时为空。
    说    明：检查候选及相关牌组目标。
   ***************************************************************************/
  std::optional<BossRelicChoice> Choose(
      StageBoss boss, battle::RelicDefinitionId relic,
      const std::vector<battle::DeckEntry>& deck = {},
      std::optional<std::size_t> stampTarget = std::nullopt);

 private:
  /***************************************************************************
    函数名称：StageIndex
    功    能：取得章节索引。
    输入参数：boss：当前首领。
    返 回 值：数量，未取得结果时为空。
    说    明：查询 BossRewards 当前保存的数据。
   ***************************************************************************/
  std::optional<std::size_t> StageIndex(StageBoss boss) const;
  std::array<std::optional<BossCardOffer>, 3> cards_{};
  std::array<std::optional<BossRelicOffer>, 3> history_{};
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_
