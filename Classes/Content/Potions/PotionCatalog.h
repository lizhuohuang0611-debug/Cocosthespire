/***************************************************************************
  文件名称：PotionCatalog.h
  功    能：提供药水目录、战斗规则及库存操作。
  调用关系：GameSession、TutorialScenario、AdventureResources 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 PotionCatalog.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 按战士、猎手、浪人、通用分段；编号不依赖品质或目录顺序。
/***************************************************************************
  类型名称：PotionId
  功    能：区分药水编号的取值。
  说    明：取值包括 BloodPotion、Ashwater、SoldiersStew、PoisonPotion、CunningPotion 等。
 ***************************************************************************/
enum class PotionId : std::uint32_t {
  BloodPotion = 101,
  Ashwater = 102,
  SoldiersStew = 103,
  PoisonPotion = 201,
  CunningPotion = 202,
  GhostInAJar = 203,
  BottleOfWine = 301,
  FocusTincture = 302,
  DuplicationPotion = 401,
  DistilledChaos = 402,
  IronHeartPotion = 403,
  RevivalPotion = 404,
  DewTonic = 405,
  SpringTonic = 406,
  SunriseTonic = 407,  // 仅兼容早期存档。
  FirePotion = 408,
  ExplosivePotion = 409,
  BlockPotion = 410,
  EnergyPotion = 411,
  SwiftPotion = 412,
  WeakPotion = 413,
  FearPotion = 414,
  BlessingOfTheForge = 415,
  StrengthPotion = 416,
  DexterityPotion = 417,
  SteroidPotion = 418,
  SpeedPotion = 419,
  RegenerationPotion = 420,
  ClarityExtract = 421,
  MutagenicOil = 422,
  SoulbindPotion = 423,
  MadnessPotion = 424,
  SolidificationPotion = 425,
  RecoveryPotion = 426,
  StabilitySerum = 427,
  FruitJuice = 428,
  ChaosPotion = 429,
  RitualPotion = 430
};

/***************************************************************************
  类型名称：PotionInfo
  功    能：保存药水信息相关的编号、名称、角色。
  说    明：通过 CanUseOutsideBattle、CanUseInBattle 提供相关操作。
 ***************************************************************************/
struct PotionInfo {
  PotionId id;
  std::string_view name;
  std::optional<CardPool> character;  // 空表示通用。
  std::optional<Rarity> rarity;       // Special 仅限指定来源生成。
  std::string_view effect;
  int outsideBattleHeal = 0;
  int outsideBattleHealPercent = 0;
  int outsideBattleMaxHp = 0;
  bool outsideBattleRefill = false;
  bool legacy = false;

  /***************************************************************************
    函数名称：CanUseOutsideBattle
    功    能：判断能否使用外部战斗。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：由 PotionInfo 提供，使用当前实例的状态。
   ***************************************************************************/
  bool CanUseOutsideBattle() const {
    return outsideBattleHeal > 0 || outsideBattleHealPercent > 0 ||
           outsideBattleMaxHp > 0 || outsideBattleRefill;
  }
  /***************************************************************************
    函数名称：CanUseInBattle
    功    能：判断能否使用中的战斗。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 PotionInfo 当前保存的数据。
   ***************************************************************************/
  bool CanUseInBattle() const;
};

// 查找含旧存档品种；正式目录和抽取品质池不包含它们。
/***************************************************************************
  函数名称：FindPotionInfo
  功    能：查找药水信息。
  输入参数：id：药水编号。
  返 回 值：药水信息指针。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const PotionInfo* FindPotionInfo(PotionId id);
/***************************************************************************
  函数名称：PotionCatalog
  功    能：取得药水目录。
  输入参数：无。
  返 回 值：药水信息列表的引用。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const std::vector<PotionInfo>& PotionCatalog();
/***************************************************************************
  函数名称：PotionCandidates
  功    能：取得药水候选。
  输入参数：character：角色定义编号；rarity：稀有度。
  返 回 值：药水编号列表。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity);
/***************************************************************************
  函数名称：RollPotion
  功    能：取得随机抽取药水。
  输入参数：character：角色定义编号；rarity：稀有度；random：用于候选抽取的随机源。
  返 回 值：药水编号，未取得结果时为空。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
std::optional<PotionId> RollPotion(CardPool character,
                                   std::optional<Rarity> rarity,
                                   battle::DecisionRandom& random);
// 局外专用的旧品种无战斗定义。
/***************************************************************************
  函数名称：FindPotionBattleDefinition
  功    能：查找药水战斗定义。
  输入参数：id：药水定义编号。
  返 回 值：药水定义指针。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const battle::PotionDefinition* FindPotionBattleDefinition(
    battle::PotionDefinitionId id);
/***************************************************************************
  函数名称：FindPotionRule
  功    能：查找药水规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：I内容规则指针。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const battle::IContentRule* FindPotionRule(battle::ContentRuleId id);

/***************************************************************************
  类型名称：PotionResult
  功    能：区分药水结果的取值。
  说    明：取值包括 Added、Replaced、Full、Blocked、Invalid。
 ***************************************************************************/
enum class PotionResult { Added, Replaced, Full, Blocked, Invalid };

// 每人一份，由上层传入实际容量和禁得状态，并校验是否处于允许用药的战斗外时机。
/***************************************************************************
  类型名称：PotionInventory
  功    能：保存药水库存相关的能否获得药水、角色、容量。
  说    明：通过 full、capacity、ExpandTo 提供相关操作。
 ***************************************************************************/
class PotionInventory {
 public:
  friend struct SaveLoadAccess;
  /***************************************************************************
    函数名称：PotionInventory
    功    能：初始化 PotionInventory 对象，接收角色、容量。
    输入参数：character：角色定义编号；capacity：缓冲区容量，默认为 3。
    返 回 值：无。
    说    明：由 PotionInventory 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit PotionInventory(CardPool character, std::size_t capacity = 3)
      : character_(character), capacity_(capacity) {}

  bool canGainPotion = true;
  /***************************************************************************
    函数名称：full
    功    能：已满。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 held_.size() >= capacity_ 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool full() const { return held_.size() >= capacity_; }
  /***************************************************************************
    函数名称：capacity
    功    能：计算数量中的读取容量。
    输入参数：无。
    返 回 值：容量。
    说    明：直接访问成员 capacity_。
   ***************************************************************************/
  std::size_t capacity() const { return capacity_; }
  /***************************************************************************
    函数名称：ExpandTo
    功    能：扩展转为。
    输入参数：capacity：缓冲区容量。
    返 回 值：无。
    说    明：由 PotionInventory 提供，使用当前实例的状态。
   ***************************************************************************/
  void ExpandTo(std::size_t capacity) {
    if (capacity > capacity_) capacity_ = capacity;
  }
  /***************************************************************************
    函数名称：held
    功    能：计算药水编号列表中的读取持有。
    输入参数：无。
    返 回 值：药水编号列表的引用。
    说    明：直接访问成员 held_。
   ***************************************************************************/
  const std::vector<PotionId>& held() const { return held_; }
  /***************************************************************************
    函数名称：pending
    功    能：读取待处理。
    输入参数：无。
    返 回 值：药水编号，通过 optional 表示结果是否存在。
    说    明：直接访问成员 pending_。
   ***************************************************************************/
  std::optional<PotionId> pending() const { return pending_; }

  // 战斗外逐瓶展示，满栏仍可展示。仅满栏时可指定替换下标；领取失败保留原选择。
  /***************************************************************************
    函数名称：Offer
    功    能：候选奖励。
    输入参数：id：药水编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Offer(PotionId id);
  // 兼容旧存档中已锁定的饮品掉落、商店商品；新奖励不可调用。
  /***************************************************************************
    函数名称：OfferSaved
    功    能：候选奖励已保存。
    输入参数：id：药水编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool OfferSaved(PotionId id);
  /***************************************************************************
    函数名称：Take
    功    能：领取当前待处理的药水。
    输入参数：replace：替换的库存槽位，默认为 std::nullopt。
    返 回 值：库存操作结果，没有待领药水时返回 Invalid。
    说    明：仅在实际加入或替换成功后清除待领取标记。
   ***************************************************************************/
  PotionResult Take(std::optional<std::size_t> replace = std::nullopt);
  /***************************************************************************
    函数名称：Skip
    功    能：跳过。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Skip();

  // 只有局外白名单可用；补满药水须用房主随机流，其他药水不读取它。
  /***************************************************************************
    函数名称：UseOutsideBattle
    功    能：使用外部战斗。
    输入参数：slot：目标槽位的索引；hp：当前生命值；maxHp：生命上限；random：用于候选抽取的随机源，
              默认为 nullptr；bark：是否标志参数，默认为 false。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool UseOutsideBattle(std::size_t slot, int& hp, int& maxHp,
                        battle::DecisionRandom* random = nullptr,
                        bool bark = false);
  /***************************************************************************
    函数名称：ReviveOutsideBattle
    功    能：取得复活外部战斗。
    输入参数：maxHp：生命上限；bark：是否标志参数。
    返 回 值：复活外部战斗。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  int ReviveOutsideBattle(int maxHp, bool bark);
  /***************************************************************************
    函数名称：ReplaceBattleContents
    功    能：替换战斗内容。
    输入参数：contents：内容。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 PotionInventory 当前保存的数据。
   ***************************************************************************/
  bool ReplaceBattleContents(
      const std::vector<battle::PotionDefinitionId>& contents);
  // 战斗内药水已由核心实际受理后移除指定槽位；失败不改变库存。
  /***************************************************************************
    函数名称：Consume
    功    能：消耗。
    输入参数：slot：目标槽位的索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Consume(std::size_t slot);

  // 炼制药水接收外部指定的非特殊品种；仅佳酿能生成一瓶酒。满栏均不留待领记录。
  /***************************************************************************
    函数名称：Generate
    功    能：将新生成的药水加入库存。
    输入参数：id：药水编号。
    返 回 值：添加结果，存在待领药水或品种不适用时返回 Invalid。
    说    明：先按角色和药水目录核对候选，再调用 Add。
   ***************************************************************************/
  PotionResult Generate(PotionId id);
  /***************************************************************************
    函数名称：GenerateWine
    功    能：生成葡萄酒。
    输入参数：无。
    返 回 值：药水结果。
    说    明：由 PotionInventory 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  PotionResult GenerateWine();

 private:
  /***************************************************************************
    函数名称：Add
    功    能：添加或替换一瓶药水。
    输入参数：id：药水编号；replace：替换的库存槽位，默认为 std::nullopt。
    返 回 值：添加、替换、拒绝或无效等库存处理结果。
    说    明：替换操作要求库存已满且下标合法。
   ***************************************************************************/
  PotionResult Add(PotionId id,
                   std::optional<std::size_t> replace = std::nullopt);

  CardPool character_;
  std::size_t capacity_;
  std::vector<PotionId> held_;
  std::optional<PotionId> pending_;
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_
