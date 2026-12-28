/***************************************************************************
  文件名称：PotionCatalog.cpp
  功    能：实现提供药水目录、战斗规则及库存操作。
  调用关系：GameSession、TutorialScenario、AdventureResources 引用本文件的实现，
            主要使用 StatusIds 中的声明。
  说    明：对应 PotionCatalog.h 的接口，文件内辅助逻辑服务于提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
#include "Content/Potions/PotionCatalog.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 PotionId，用于游戏内容中的编号。
 ***************************************************************************/
using Id = PotionId;
using namespace battle;

constexpr ContentRuleId kBloodPotionHealRule{6001};
constexpr int kBloodHeal = 20, kFruitJuiceMaxHp = 5, kRevivalHeal = 25;

/***************************************************************************
  函数名称：PercentOf
  功    能：取得百分比的。
  输入参数：amount：本次数值变化量；percent：百分比。
  返 回 值：百分比的。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
int PercentOf(int amount, int percent) {
  return static_cast<int>(
      std::min<std::int64_t>(static_cast<std::int64_t>(amount) * percent / 100,
                             std::numeric_limits<int>::max()));
}

/***************************************************************************
  类型名称：BloodPotionHealRule
  功    能：组织鲜血药水治疗规则的评估。
  说    明：继承 IContentRule，实现 evaluate。
 ***************************************************************************/
class BloodPotionHealRule final : public IContentRule {
 public:
  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：32 位有符号整数列表参数。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (args.size() != 1 || args.front() <= 0) return {};
    for (const auto& combatant : view.combatants) {
      if (combatant.id != view.actor) continue;
      return {{TargetBinding::Actor,
               HealSpec{PercentOf(combatant.maxHp, args.front())}}};
    }
    return {};
  }
};

constexpr auto kShared = std::nullopt;
constexpr auto kCommon = Rarity::Common, kUncommon = Rarity::Uncommon,
               kRare = Rarity::Rare;
constexpr std::array<PotionInfo, 3> kLegacy{{
    {Id::DewTonic, "凝露饮", kShared, kCommon, "战斗外恢复 6 点生命。", 6, 0, 0,
     false, true},
    {Id::SpringTonic, "暖泉饮", kShared, kUncommon, "战斗外恢复 12 点生命。",
     12, 0, 0, false, true},
    {Id::SunriseTonic, "朝阳饮", kShared, kRare, "战斗外恢复 20 点生命。", 20,
     0, 0, false, true},
}};

/***************************************************************************
  函数名称：HasPotionPool
  功    能：检查是否存在药水候选池。
  输入参数：character：角色定义编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
bool HasPotionPool(CardPool character) {
  return character == CardPool::Ironclad || character == CardPool::Silent ||
         character == CardPool::Ronin;
}

/***************************************************************************
  函数名称：FitsCharacter
  功    能：适配角色。
  输入参数：character：角色定义编号；info：目录条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 HasPotionPool。
 ***************************************************************************/
bool FitsCharacter(CardPool character, const PotionInfo* info) {
  return HasPotionPool(character) && info &&
         (!info->character || info->character == character);
}

/***************************************************************************
  函数名称：RegularFor
  功    能：常规对应。
  输入参数：character：角色定义编号；info：目录条目；allowSaved：是否允许已保存，默认为 false。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FitsCharacter。
 ***************************************************************************/
bool RegularFor(CardPool character, const PotionInfo* info,
                bool allowSaved = false) {
  return FitsCharacter(character, info) && info->rarity != Rarity::Special &&
         (!info->legacy || allowSaved);
}

/***************************************************************************
  函数名称：Actor
  功    能：取得施放者。
  输入参数：effect：当前效果。
  返 回 值：待执行的效果规格。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
EffectSpec Actor(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::Actor, std::move(effect)};
}

/***************************************************************************
  函数名称：Enemy
  功    能：构造药水的敌人效果配置。
  输入参数：effect：当前效果。
  返 回 值：待执行的效果规格。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
EffectSpec Enemy(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::CommandTargets, std::move(effect)};
}

/***************************************************************************
  函数名称：AllEnemies
  功    能：取得全部敌人。
  输入参数：effect：当前效果。
  返 回 值：待执行的效果规格。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
EffectSpec AllEnemies(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                             std::move(effect)};
}

/***************************************************************************
  函数名称：Status
  功    能：构造药水的状态效果配置。
  输入参数：id：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：待执行的效果规格。
  说    明：处理过程中调用 Actor。
 ***************************************************************************/
EffectSpec Status(StatusTypeId id, int stacks) {
  return Actor(ApplyStatusSpec{id, stacks});
}

constexpr TargetRule kSingleEnemy{TargetDomain::LivingEnemies, 1, 1};
/***************************************************************************
  类型名称：Runtime
  功    能：为运行时定义类型别名。
  说    明：对应 PotionRuntimeEffect，用于游戏内容中的运行时。
 ***************************************************************************/
using Runtime = PotionRuntimeEffect;

/***************************************************************************
  函数名称：Active
  功    能：构造药水的活跃效果配置。
  输入参数：id：待定位的编号；effects：按声明顺序排列的效果；targets：按选择顺序提供的目标集合，默认为 {}；
            aid：是否支援，默认为 false；runtime：运行时，默认为 Runtime::None；
            amount：本次数值变化量，默认为 0。
  返 回 值：药水定义。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PotionDefinition Active(Id id, std::vector<EffectSpec> effects,
                        TargetRule targets = {}, bool aid = false,
                        Runtime runtime = Runtime::None, int amount = 0) {
  return {static_cast<PotionDefinitionId>(id),
          targets,
          std::move(effects),
          runtime,
          amount,
          true,
          0,
          aid};
}

/***************************************************************************
  函数名称：Aids
  功    能：构造药水的援助效果配置。
  输入参数：id：待定位的编号；effects：按声明顺序排列的效果。
  返 回 值：药水定义。
  说    明：处理过程中调用 Active。
 ***************************************************************************/
PotionDefinition Aids(Id id, std::vector<EffectSpec> effects) {
  return Active(id, std::move(effects), {}, true);
}

}  // namespace

/***************************************************************************
  函数名称：PotionCatalog
  功    能：取得药水目录。
  输入参数：无。
  返 回 值：药水信息列表的引用。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const std::vector<PotionInfo>& PotionCatalog() {
  static const std::vector<PotionInfo> catalog{
      {Id::BloodPotion, "鲜血药水", CardPool::Ironclad, kCommon,
       "恢复最大生命值的 20%。", 0, kBloodHeal},
      {Id::Ashwater, "灰水", CardPool::Ironclad, kUncommon, "消耗任意张手牌。"},
      {Id::SoldiersStew, "士兵炖汤", CardPool::Ironclad, kRare,
       "本战名称含“打击”的牌获得 1 层重放。"},
      {Id::PoisonPotion, "毒药水", CardPool::Silent, kCommon,
       "对一个敌人施加 6 层中毒。"},
      {Id::CunningPotion, "狡诈药水", CardPool::Silent, kUncommon,
       "向手牌加入 3 张小刀+，溢出进入弃牌堆。"},
      {Id::GhostInAJar, "罐装幽灵", CardPool::Silent, kRare,
       "获得 1 层无实体。"},
      {Id::BottleOfWine, "一瓶酒", CardPool::Ronin, Rarity::Special,
       "仅佳酿生成。获得 1 层易伤、2 点能量，抽 2 张牌。"},
      {Id::FocusTincture, "专注酊剂", CardPool::Ronin, kUncommon,
       "获得 3 点专注。"},
      {Id::FirePotion, "火焰药水", kShared, kCommon,
       "对一个敌人造成 20 点非攻击伤害。"},
      {Id::ExplosivePotion, "爆炸药水", kShared, kCommon,
       "对所有敌人各造成 10 点非攻击伤害。"},
      {Id::BlockPotion, "格挡药水", kShared, kCommon, "获得 12 点格挡。"},
      {Id::EnergyPotion, "能量药水", kShared, kCommon, "获得 2 点能量。"},
      {Id::SwiftPotion, "迅捷药水", kShared, kCommon, "抽 3 张牌。"},
      {Id::WeakPotion, "虚弱药水", kShared, kCommon,
       "对一个敌人施加 3 层虚弱。"},
      {Id::FearPotion, "恐惧药水", kShared, kCommon,
       "对一个敌人施加 3 层易伤。"},
      {Id::BlessingOfTheForge, "锻造祝福", kShared, kCommon,
       "本战升级所有可升级的手牌。"},
      {Id::StrengthPotion, "力量药水", kShared, kCommon, "获得 2 点力量。"},
      {Id::DexterityPotion, "敏捷药水", kShared, kCommon, "获得 2 点敏捷。"},
      {Id::SteroidPotion, "类固醇药水", kShared, kCommon,
       "获得 5 点临时力量。"},
      {Id::SpeedPotion, "速度药水", kShared, kCommon, "获得 5 点临时敏捷。"},
      {Id::RegenerationPotion, "再生药水", kShared, kUncommon,
       "获得 5 层再生。"},
      {Id::DuplicationPotion, "复制药水", kShared, kUncommon,
       "本回合下一张实际打出的牌额外执行 1 次。"},
      {Id::ClarityExtract, "明晰提取物", kShared, kUncommon,
       "立刻抽 1 张牌，之后 3 个回合各额外抽 1 张。"},
      {Id::MutagenicOil, "异鱼之油", kShared, kUncommon,
       "获得 1 点力量和 1 点敏捷。"},
      {Id::SoulbindPotion, "缚魂药水", kShared, kUncommon,
       "对所有敌人各施加 1 层虚弱和 1 层易伤。"},
      {Id::MadnessPotion, "癫狂之触", kShared, kUncommon,
       "选择一张可用且可调整费用的非 X 费手牌，本战费用变为 0。"},
      {Id::SolidificationPotion, "固化药水", kShared, kUncommon,
       "当前格挡变为原来的 3 倍。"},
      {Id::RecoveryPotion, "痊愈药水", kShared, kUncommon,
       "获得 1 点能量，抽 2 张牌。"},
      {Id::StabilitySerum, "稳定血清", kShared, kUncommon,
       "连续两个回合结束时保留手牌。"},
      {Id::IronHeartPotion, "铁心药水", kShared, kUncommon, "获得 7 层覆甲。"},
      {Id::DistilledChaos, "蒸馏混沌", kShared, kUncommon,
       "依次尝试自动打出本人抽牌堆顶部 3 张牌。"},
      {Id::RevivalPotion, "复生药水", kShared, kRare,
       "生命归零时自动消耗，恢复最大生命的 25%。"},
      {Id::FruitJuice, "果汁", kShared, kRare, "最大生命和当前生命各增加 5。",
       0, 0, kFruitJuiceMaxHp},
      {Id::ChaosPotion, "混沌药水", kShared, kRare,
       "消耗本瓶后，随机生成药水补满自己的所有空栏。", 0, 0, 0, true},
      {Id::RitualPotion, "仪式药水", kShared, kRare,
       "获得 1 层仪式，每回合结束按仪式层数获得力量。"},
  };
  return catalog;
}

/***************************************************************************
  函数名称：FindPotionInfo
  功    能：查找药水信息。
  输入参数：id：药水编号。
  返 回 值：药水信息指针，未找到时返回 nullptr。
  说    明：处理过程中调用 PotionCatalog。
 ***************************************************************************/
const PotionInfo* FindPotionInfo(PotionId id) {
  for (const auto& info : PotionCatalog())
    if (info.id == id) return &info;
  for (const auto& info : kLegacy)
    if (info.id == id) return &info;
  return nullptr;
}

/***************************************************************************
  函数名称：FindPotionBattleDefinition
  功    能：查找药水战斗定义。
  输入参数：id：药水定义编号。
  返 回 值：药水定义指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Active、Actor、Status。
 ***************************************************************************/
const PotionDefinition* FindPotionBattleDefinition(PotionDefinitionId id) {
  static const std::array<PotionDefinition, 35> definitions{{
      Active(Id::BloodPotion,
             {CustomEffectSpec{kBloodPotionHealRule, {kBloodHeal}}}),
      Active(Id::Ashwater,
             {Actor(RequestChoiceSpec{TargetRule{TargetDomain::OwnHand, 0, 255},
                                      std::nullopt}),
              PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                                  MoveChosenCardsSpec{CardZone::Exhaust}}}),
      Active(Id::SoldiersStew, {Status(kReplayStrikeStatus, 1)}),
      Active(Id::PoisonPotion, {Enemy(ApplyStatusSpec{kPoisonStatus, 6})},
             kSingleEnemy),
      Active(Id::CunningPotion,
             {Actor(GenerateCardsSpec{
                 {CardGenerationEntry{CardId(CardPool::Special, 2), true}},
                 3,
                 CardZone::Hand})}),
      Active(Id::GhostInAJar, {Status(kIntangibleStatus, 1)}),
      Active(Id::BottleOfWine,
             {Status(kVulnerableStatus, 1), Actor(GainEnergySpec{2}),
              Actor(DrawCardsSpec{2})}),
      Active(Id::FocusTincture, {Status(kFocusStatus, 3)}),
      Active(Id::FirePotion, {Enemy(DirectDamageSpec{20})}, kSingleEnemy),
      Active(Id::ExplosivePotion, {AllEnemies(DirectDamageSpec{10})}),
      Aids(Id::BlockPotion, {Actor(GainBlockSpec{12})}),
      Aids(Id::EnergyPotion, {Actor(GainEnergySpec{2})}),
      Aids(Id::SwiftPotion, {Actor(DrawCardsSpec{3})}),
      Active(Id::WeakPotion, {Enemy(ApplyStatusSpec{kWeakStatus, 3})},
             kSingleEnemy),
      Active(Id::FearPotion, {Enemy(ApplyStatusSpec{kVulnerableStatus, 3})},
             kSingleEnemy),
      Active(Id::BlessingOfTheForge,
             {Actor(ModifyCardsSpec{CardSet::Hand, CardChange::Upgrade,
                                    ChangeDuration::Battle})}),
      Aids(Id::StrengthPotion, {Status(kStrengthStatus, 2)}),
      Aids(Id::DexterityPotion, {Status(kDexterityStatus, 2)}),
      Active(Id::SteroidPotion, {Status(kTemporaryStrengthStatus, 5)}),
      Active(Id::SpeedPotion, {Status(kTemporaryDexterityStatus, 5)}),
      Aids(Id::RegenerationPotion, {Status(kRegenerationStatus, 5)}),
      Active(Id::DuplicationPotion, {}, {}, false, Runtime::ReplayNextCard, 1),
      Active(Id::ClarityExtract, {Actor(DrawCardsSpec{1})}, {}, false,
             Runtime::ExtraDrawNextThreeTurns, 1),
      Aids(Id::MutagenicOil,
           {Status(kStrengthStatus, 1), Status(kDexterityStatus, 1)}),
      Active(Id::SoulbindPotion,
             {AllEnemies(ApplyStatusSpec{kWeakStatus, 1}),
              AllEnemies(ApplyStatusSpec{kVulnerableStatus, 1})}),
      Active(Id::MadnessPotion, {}, {}, false, Runtime::SetHandCardCostZero, 1),
      Active(Id::SolidificationPotion, {}, {}, true, Runtime::MultiplyBlock, 2),
      Aids(Id::RecoveryPotion,
           {Actor(GainEnergySpec{1}), Actor(DrawCardsSpec{2})}),
      Active(Id::StabilitySerum, {}, {}, false, Runtime::RetainHand, 2),
      Aids(Id::IronHeartPotion, {Status(kPlatingStatus, 7)}),
      Active(Id::DistilledChaos, {Actor(AutoPlaySpec{3, false, false})}),
      {static_cast<PotionDefinitionId>(Id::RevivalPotion),
       {},
       {},
       Runtime::None,
       0,
       false,
       kRevivalHeal},
      Active(Id::FruitJuice, {}, {}, false, Runtime::GrowMaxHp,
             kFruitJuiceMaxHp),
      Active(Id::ChaosPotion, {}, {}, false, Runtime::FillSlots),
      Active(Id::RitualPotion, {}, {}, false, Runtime::Ritual, 1),
  }};
  for (const auto& potion : definitions)
    if (potion.id == id) return &potion;
  return nullptr;
}

/***************************************************************************
  函数名称：PotionInfo::CanUseInBattle
  功    能：判断能否使用中的战斗。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 FindPotionBattleDefinition。
 ***************************************************************************/
bool PotionInfo::CanUseInBattle() const {
  const auto* definition =
      FindPotionBattleDefinition(static_cast<PotionDefinitionId>(id));
  return definition && definition->active;
}

/***************************************************************************
  函数名称：FindPotionRule
  功    能：查找药水规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：I内容规则指针。
  说    明：用于游戏内容中的提供药水目录、战斗规则及库存操作。
 ***************************************************************************/
const IContentRule* FindPotionRule(ContentRuleId id) {
  static const BloodPotionHealRule rule;
  return id == kBloodPotionHealRule ? &rule : nullptr;
}

/***************************************************************************
  函数名称：PotionCandidates
  功    能：取得药水候选。
  输入参数：character：角色定义编号；rarity：稀有度。
  返 回 值：药水编号列表。
  说    明：处理过程中调用 PotionCatalog、RegularFor。
 ***************************************************************************/
std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity) {
  std::vector<PotionId> ids;
  if (rarity != kCommon && rarity != kUncommon && rarity != kRare) return ids;
  for (const auto& info : PotionCatalog()) {
    if (info.rarity == rarity && RegularFor(character, &info))
      ids.push_back(info.id);
  }
  return ids;
}

/***************************************************************************
  函数名称：RollPotion
  功    能：取得随机抽取药水。
  输入参数：character：角色定义编号；rarity：稀有度；random：用于候选抽取的随机源。
  返 回 值：药水编号，未取得结果时为空。
  说    明：处理过程中调用 HasPotionPool、random.uniformIndex、PotionCandidates。
 ***************************************************************************/
std::optional<PotionId> RollPotion(CardPool character,
                                   std::optional<Rarity> rarity,
                                   DecisionRandom& random) {
  if (!HasPotionPool(character)) return std::nullopt;
  if (!rarity) {
    const auto roll = random.uniformIndex(100);
    if (roll >= 100) return std::nullopt;
    rarity = roll < 65 ? kCommon : roll < 90 ? kUncommon : kRare;
  }
  const auto pool = PotionCandidates(character, *rarity);
  if (pool.empty()) return std::nullopt;
  const auto index =
      random.uniformIndex(static_cast<std::uint32_t>(pool.size()));
  return index < pool.size() ? std::optional<PotionId>{pool[index]}
                             : std::nullopt;
}

/***************************************************************************
  函数名称：PotionInventory::Offer
  功    能：候选奖励。
  输入参数：id：药水编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 RegularFor、FindPotionInfo、OfferSaved。
 ***************************************************************************/
bool PotionInventory::Offer(PotionId id) {
  if (!RegularFor(character_, FindPotionInfo(id))) return false;
  return OfferSaved(id);
}

/***************************************************************************
  函数名称：PotionInventory::OfferSaved
  功    能：候选奖励已保存。
  输入参数：id：药水编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 RegularFor、FindPotionInfo。
 ***************************************************************************/
bool PotionInventory::OfferSaved(PotionId id) {
  if (pending_ || !canGainPotion ||
      !RegularFor(character_, FindPotionInfo(id), true))
    return false;
  pending_ = id;
  return true;
}

/***************************************************************************
  函数名称：PotionInventory::Add
  功    能：添加或替换一瓶药水。
  输入参数：id：药水编号；replace：替换的库存槽位。
  返 回 值：添加、替换、拒绝或无效等库存处理结果。
  说    明：替换操作要求库存已满且下标合法。
 ***************************************************************************/
PotionResult PotionInventory::Add(PotionId id,
                                  std::optional<std::size_t> replace) {
  if (!canGainPotion) return PotionResult::Blocked;
  if (replace) {
    if (!full() || *replace >= held_.size()) return PotionResult::Invalid;
    held_[*replace] = id;
    return PotionResult::Replaced;
  }
  if (full()) return PotionResult::Full;
  held_.push_back(id);
  return PotionResult::Added;
}

/***************************************************************************
  函数名称：PotionInventory::Take
  功    能：领取当前待处理的药水。
  输入参数：replace：替换的库存槽位。
  返 回 值：库存操作结果，没有待领药水时返回 Invalid。
  说    明：仅在实际加入或替换成功后清除待领取标记。
 ***************************************************************************/
PotionResult PotionInventory::Take(std::optional<std::size_t> replace) {
  if (!pending_) return PotionResult::Invalid;
  const auto result = Add(*pending_, replace);
  if (result == PotionResult::Added || result == PotionResult::Replaced)
    pending_.reset();
  return result;
}

/***************************************************************************
  函数名称：PotionInventory::Skip
  功    能：跳过。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool PotionInventory::Skip() {
  if (!pending_) return false;
  pending_.reset();
  return true;
}

/***************************************************************************
  函数名称：PotionInventory::UseOutsideBattle
  功    能：使用外部战斗。
  输入参数：slot：目标槽位的索引；hp：当前生命值；maxHp：生命上限；random：用于候选抽取的随机源；
            bark：是否标志参数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FindPotionInfo、info->CanUseOutsideBattle、next.Consume。
 ***************************************************************************/
bool PotionInventory::UseOutsideBattle(std::size_t slot, int& hp, int& maxHp,
                                       DecisionRandom* random, bool bark) {
  if (slot >= held_.size() || hp <= 0 || hp > maxHp) return false;
  const auto* info = FindPotionInfo(held_[slot]);
  if (!info || !info->CanUseOutsideBattle()) return false;
  if (info->outsideBattleRefill) {
    if (!canGainPotion || !random) return false;
    // 先在副本上消耗本瓶，按实际空栏量生成；随机源失败不改动真实库存及待领取品种。
    auto next = *this;
    next.Consume(slot);
    while (!next.full()) {
      const auto id = RollPotion(character_, std::nullopt, *random);
      if (!id || next.Add(*id) != PotionResult::Added) return false;
    }
    held_ = std::move(next.held_);
    return true;
  }
  // 旧档饮品沿用旧治疗；神圣树皮作用于正式品种的数值。
  const int factor = bark && !info->legacy ? 2 : 1;
  if (info->outsideBattleMaxHp > 0) {
    const int gain = std::min(info->outsideBattleMaxHp * factor,
                              std::numeric_limits<int>::max() - maxHp);
    if (gain <= 0) return false;
    maxHp += gain;
    hp += gain;
  } else {
    const int amount =
        info->outsideBattleHealPercent > 0
            ? PercentOf(maxHp, info->outsideBattleHealPercent * factor)
            : info->outsideBattleHeal * factor;
    const int gain = std::min(amount, maxHp - hp);
    if (gain <= 0) return false;
    hp += gain;
  }
  return Consume(slot);
}

/***************************************************************************
  函数名称：PotionInventory::ReviveOutsideBattle
  功    能：取得复活外部战斗。
  输入参数：maxHp：生命上限；bark：是否标志参数。
  返 回 值：复活外部战斗。
  说    明：处理过程中调用 PercentOf。
 ***************************************************************************/
int PotionInventory::ReviveOutsideBattle(int maxHp, bool bark) {
  if (maxHp <= 0) return 0;
  const auto it = std::find(held_.begin(), held_.end(), Id::RevivalPotion);
  if (it == held_.end()) return 0;
  held_.erase(it);
  return std::max(1, PercentOf(maxHp, bark ? kRevivalHeal * 2 : kRevivalHeal));
}

/***************************************************************************
  函数名称：PotionInventory::ReplaceBattleContents
  功    能：替换战斗内容。
  输入参数：contents：内容。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FitsCharacter、FindPotionInfo。
 ***************************************************************************/
bool PotionInventory::ReplaceBattleContents(
    const std::vector<PotionDefinitionId>& contents) {
  if (contents.size() > capacity_) return false;
  std::vector<PotionId> replacement;
  replacement.reserve(contents.size());
  for (const auto content : contents) {
    const auto id = static_cast<PotionId>(content);
    if (!FitsCharacter(character_, FindPotionInfo(id))) return false;
    replacement.push_back(id);
  }
  held_ = std::move(replacement);
  return true;
}

/***************************************************************************
  函数名称：PotionInventory::Consume
  功    能：消耗。
  输入参数：slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool PotionInventory::Consume(std::size_t slot) {
  if (slot >= held_.size()) return false;
  held_.erase(held_.begin() + static_cast<std::ptrdiff_t>(slot));
  return true;
}

/***************************************************************************
  函数名称：PotionInventory::Generate
  功    能：将新生成的药水加入库存。
  输入参数：id：药水编号。
  返 回 值：添加结果，存在待领药水或品种不适用时返回 Invalid。
  说    明：先按角色和药水目录核对候选，再调用 Add。
 ***************************************************************************/
PotionResult PotionInventory::Generate(PotionId id) {
  if (pending_ || !RegularFor(character_, FindPotionInfo(id)))
    return PotionResult::Invalid;
  return Add(id);
}

/***************************************************************************
  函数名称：PotionInventory::GenerateWine
  功    能：生成葡萄酒。
  输入参数：无。
  返 回 值：药水结果。
  说    明：处理过程中调用 Add。
 ***************************************************************************/
PotionResult PotionInventory::GenerateWine() {
  if (pending_ || character_ != CardPool::Ronin) return PotionResult::Invalid;
  return Add(PotionId::BottleOfWine);
}

}  // namespace cts::content
