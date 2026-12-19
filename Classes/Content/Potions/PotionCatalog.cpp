#include "Content/Potions/PotionCatalog.h"

#include <algorithm>

namespace cts::content {
namespace {

// 未定品质可按明确名称核对发放，但不参与任何品质筛选。
bool RegularFor(CardPool character, const PotionInfo* info) {
  return (character == CardPool::Ironclad || character == CardPool::Silent || character == CardPool::Ronin) &&
         info && (!info->character || info->character == character) && info->rarity != Rarity::Special;
}

}  // namespace

const std::vector<PotionInfo>& PotionCatalog() {
  using Id = PotionId;
  static const std::vector<PotionInfo> catalog{
      // 战士、猎手角色设计索引所列的六瓶，数值按各自的 Spire Codex 药水条目核对。
      {Id::BloodPotion, "鲜血药水", CardPool::Ironclad, Rarity::Common, "恢复最大生命值的 20%。"},
      {Id::Ashwater, "灰水", CardPool::Ironclad, Rarity::Uncommon, "消耗任意张手牌。"},
      {Id::SoldiersStew, "士兵炖汤", CardPool::Ironclad, Rarity::Rare,
       "本场战斗中，名称含有“打击”的牌均获得 1 层重放。"},
      {Id::PoisonPotion, "毒药水", CardPool::Silent, Rarity::Common, "施加 6 层中毒。"},
      {Id::CunningPotion, "狡诈药水", CardPool::Silent, Rarity::Uncommon, "向手牌加入 3 张小刀+。"},
      {Id::GhostInAJar, "罐装幽灵", CardPool::Silent, Rarity::Rare, "获得 1 层无实体。"},
      {Id::BottleOfWine, "一瓶酒", CardPool::Ronin, Rarity::Special,
       "仅由佳酿生成。获得 1 层易伤、2 点能量，抽 2 张牌。"},
      {Id::FocusTincture, "专注酊剂", CardPool::Ronin, std::nullopt, "获得 3 点专注。"},
      // 无色卡牌设计、通用遗物设计只明确了这些交互，不套用其他版本或遗物的数值。
      {Id::DuplicationPotion, "复制药水", std::nullopt, std::nullopt,
       "本回合下一张实际打出的牌额外打出 1 次，与重放相加，不递归。"},
      {Id::DistilledChaos, "蒸馏混沌", std::nullopt, std::nullopt,
       "自动打出牌，免能量但仍检查其他支付条件；张数未定。"},
      {Id::IronHeartPotion, "铁心药水", std::nullopt, std::nullopt,
       "获得与护喉甲共用的覆甲，每轮减 1 层；药水提供的层数未定。"},
      {Id::RevivalPotion, "复生药水", std::nullopt, std::nullopt,
       "濒死时复生，恢复量未定；建议先于蜥蜴尾巴判定。"},
      // 原创试玩配置：仅限战斗外使用，不推断原有药水的使用时机。
      {Id::DewTonic, "凝露饮", std::nullopt, Rarity::Common, "战斗外恢复 6 点生命。", 6},
      {Id::SpringTonic, "暖泉饮", std::nullopt, Rarity::Uncommon, "战斗外恢复 12 点生命。", 12},
      {Id::SunriseTonic, "朝阳饮", std::nullopt, Rarity::Rare, "战斗外恢复 20 点生命。", 20},
  };
  return catalog;
}

const PotionInfo* FindPotionInfo(PotionId id) {
  for (const auto& info : PotionCatalog()) {
    if (info.id == id) return &info;
  }
  return nullptr;
}

std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity) {
  std::vector<PotionId> ids;
  if (rarity != Rarity::Common && rarity != Rarity::Uncommon && rarity != Rarity::Rare) return ids;
  for (const auto& info : PotionCatalog()) {
    if (info.rarity == rarity && RegularFor(character, &info)) ids.push_back(info.id);
  }
  return ids;
}

bool PotionInventory::Offer(PotionId id) {
  if (pending_ || !canGainPotion || !RegularFor(character_, FindPotionInfo(id))) return false;
  pending_ = id;
  return true;
}

PotionResult PotionInventory::Add(PotionId id, std::optional<std::size_t> replace) {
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
  if (result == PotionResult::Added || result == PotionResult::Replaced) pending_.reset();
  return result;
}

bool PotionInventory::Skip() {
  if (!pending_) return false;
  pending_.reset();
  return true;
}

bool PotionInventory::UseOutsideBattle(std::size_t slot, int& hp, int& maxHp) {
  if (slot >= held_.size() || hp <= 0 || hp >= maxHp) return false;
  const auto* info = FindPotionInfo(held_[slot]);
  if (!info || info->outsideBattleHeal <= 0) return false;
  hp += std::min(info->outsideBattleHeal, maxHp - hp);
  held_.erase(held_.begin() + slot);
  return true;
}

PotionResult PotionInventory::Generate(PotionId id) {
  if (pending_ || !RegularFor(character_, FindPotionInfo(id))) return PotionResult::Invalid;
  return Add(id);
}

PotionResult PotionInventory::GenerateWine() {
  if (pending_ || character_ != CardPool::Ronin) return PotionResult::Invalid;
  return Add(PotionId::BottleOfWine);
}

}  // namespace cts::content
