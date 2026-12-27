#include "Content/Potions/PotionCatalog.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
using Id = PotionId;
using namespace battle;

constexpr ContentRuleId kBloodPotionHealRule{6001};
constexpr int kBloodHeal = 20, kFruitJuiceMaxHp = 5, kRevivalHeal = 25;

int PercentOf(int amount, int percent) {
  return static_cast<int>(
      std::min<std::int64_t>(static_cast<std::int64_t>(amount) * percent / 100,
                             std::numeric_limits<int>::max()));
}

class BloodPotionHealRule final : public IContentRule {
 public:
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

bool HasPotionPool(CardPool character) {
  return character == CardPool::Ironclad || character == CardPool::Silent ||
         character == CardPool::Ronin;
}

bool FitsCharacter(CardPool character, const PotionInfo* info) {
  return HasPotionPool(character) && info &&
         (!info->character || info->character == character);
}

bool RegularFor(CardPool character, const PotionInfo* info,
                bool allowSaved = false) {
  return FitsCharacter(character, info) && info->rarity != Rarity::Special &&
         (!info->legacy || allowSaved);
}

EffectSpec Actor(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::Actor, std::move(effect)};
}

EffectSpec Enemy(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::CommandTargets, std::move(effect)};
}

EffectSpec AllEnemies(PrimitiveEffect effect) {
  return PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                             std::move(effect)};
}

EffectSpec Status(StatusTypeId id, int stacks) {
  return Actor(ApplyStatusSpec{id, stacks});
}

constexpr TargetRule kSingleEnemy{TargetDomain::LivingEnemies, 1, 1};
using Runtime = PotionRuntimeEffect;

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

PotionDefinition Aids(Id id, std::vector<EffectSpec> effects) {
  return Active(id, std::move(effects), {}, true);
}

}  // namespace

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

const PotionInfo* FindPotionInfo(PotionId id) {
  for (const auto& info : PotionCatalog())
    if (info.id == id) return &info;
  for (const auto& info : kLegacy)
    if (info.id == id) return &info;
  return nullptr;
}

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

bool PotionInfo::CanUseInBattle() const {
  const auto* definition =
      FindPotionBattleDefinition(static_cast<PotionDefinitionId>(id));
  return definition && definition->active;
}

const IContentRule* FindPotionRule(ContentRuleId id) {
  static const BloodPotionHealRule rule;
  return id == kBloodPotionHealRule ? &rule : nullptr;
}

std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity) {
  std::vector<PotionId> ids;
  if (rarity != kCommon && rarity != kUncommon && rarity != kRare) return ids;
  for (const auto& info : PotionCatalog()) {
    if (info.rarity == rarity && RegularFor(character, &info))
      ids.push_back(info.id);
  }
  return ids;
}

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

bool PotionInventory::Offer(PotionId id) {
  if (!RegularFor(character_, FindPotionInfo(id))) return false;
  return OfferSaved(id);
}

bool PotionInventory::OfferSaved(PotionId id) {
  if (pending_ || !canGainPotion ||
      !RegularFor(character_, FindPotionInfo(id), true))
    return false;
  pending_ = id;
  return true;
}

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

PotionResult PotionInventory::Take(std::optional<std::size_t> replace) {
  if (!pending_) return PotionResult::Invalid;
  const auto result = Add(*pending_, replace);
  if (result == PotionResult::Added || result == PotionResult::Replaced)
    pending_.reset();
  return result;
}

bool PotionInventory::Skip() {
  if (!pending_) return false;
  pending_.reset();
  return true;
}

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

int PotionInventory::ReviveOutsideBattle(int maxHp, bool bark) {
  if (maxHp <= 0) return 0;
  const auto it = std::find(held_.begin(), held_.end(), Id::RevivalPotion);
  if (it == held_.end()) return 0;
  held_.erase(it);
  return std::max(1, PercentOf(maxHp, bark ? kRevivalHeal * 2 : kRevivalHeal));
}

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

bool PotionInventory::Consume(std::size_t slot) {
  if (slot >= held_.size()) return false;
  held_.erase(held_.begin() + static_cast<std::ptrdiff_t>(slot));
  return true;
}

PotionResult PotionInventory::Generate(PotionId id) {
  if (pending_ || !RegularFor(character_, FindPotionInfo(id)))
    return PotionResult::Invalid;
  return Add(id);
}

PotionResult PotionInventory::GenerateWine() {
  if (pending_ || character_ != CardPool::Ronin) return PotionResult::Invalid;
  return Add(PotionId::BottleOfWine);
}

}  // namespace cts::content
