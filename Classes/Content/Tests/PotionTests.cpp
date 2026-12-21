#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "Content/Potions/PotionCatalog.h"

namespace {
using namespace cts::content;
using Id = PotionId;
using Result = PotionResult;
constexpr auto iron = CardPool::Ironclad;
constexpr auto silent = CardPool::Silent;
constexpr auto ronin = CardPool::Ronin;

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void Catalog() {
  std::set<Id> ids;
  std::set<std::string_view> names;
  for (const auto& info : PotionCatalog()) {
    Check(ids.insert(info.id).second && names.insert(info.name).second && !info.name.empty() &&
          !info.effect.empty() && FindPotionInfo(info.id) == &info, "药水编号、名称、效果或查找错误");
  }
  Check(ids.size() == 15 && !FindPotionInfo(Id{}) && !FindPotionInfo(static_cast<Id>(999)),
        "药水目录数量或无效编号处理错误");

  const auto regular = [](Id id, std::string_view name, CardPool hero, Rarity rarity, Id shared) {
    const auto* info = FindPotionInfo(id);
    Check(info && info->name == name && info->character == hero && info->rarity == rarity &&
          !info->outsideBattleHeal && PotionCandidates(hero, rarity) == std::vector<Id>{id, shared},
          "角色设计池应只合并同品质通用药水，不自动开放局外使用");
  };
  regular(Id::BloodPotion, "鲜血药水", iron, Rarity::Common, Id::DewTonic);
  regular(Id::Ashwater, "灰水", iron, Rarity::Uncommon, Id::SpringTonic);
  regular(Id::SoldiersStew, "士兵炖汤", iron, Rarity::Rare, Id::SunriseTonic);
  regular(Id::PoisonPotion, "毒药水", silent, Rarity::Common, Id::DewTonic);
  regular(Id::CunningPotion, "狡诈药水", silent, Rarity::Uncommon, Id::SpringTonic);
  regular(Id::GhostInAJar, "罐装幽灵", silent, Rarity::Rare, Id::SunriseTonic);

  const auto* wine = FindPotionInfo(Id::BottleOfWine);
  const auto* focus = FindPotionInfo(Id::FocusTincture);
  Check(wine && wine->name == "一瓶酒" && wine->character == ronin && wine->rarity == Rarity::Special &&
        focus && focus->name == "专注酊剂" && focus->character == ronin && !focus->rarity,
        "浪人指定生成和品质未定应分开记录");
  for (auto id : {Id::DuplicationPotion, Id::DistilledChaos, Id::IronHeartPotion, Id::RevivalPotion}) {
    const auto* info = FindPotionInfo(id);
    Check(info && !info->character && !info->rarity, "通用药水不应指定角色或猜测品质");
  }
  Check(PotionCandidates(ronin, Rarity::Common) == std::vector<Id>{Id::DewTonic} &&
        PotionCandidates(ronin, Rarity::Uncommon) == std::vector<Id>{Id::SpringTonic} &&
        PotionCandidates(ronin, Rarity::Rare) == std::vector<Id>{Id::SunriseTonic} &&
        PotionCandidates(ronin, Rarity::Special).empty(), "特殊来源或品质未定条目不应参与抽取");
  for (auto rarity : {Rarity::Common, Rarity::Uncommon, Rarity::Rare}) {
    Check(PotionCandidates(CardPool::Colorless, rarity).empty() &&
          PotionCandidates(CardPool::Special, rarity).empty(), "非角色不能领取通用药水");
  }
}

void Rewards() {
  PotionInventory bag(iron);
  Check(!bag.Offer(Id{}) && !bag.Offer(Id::PoisonPotion) && !bag.Skip() && bag.Take() == Result::Invalid,
        "非法或跨角色发放不应留下待领记录");
  Check(bag.Offer(Id::BloodPotion) && !bag.Offer(Id::Ashwater) && bag.Take(0) == Result::Invalid &&
        bag.pending() == Id::BloodPotion && bag.Take() == Result::Added && !bag.pending() &&
        bag.Take() == Result::Invalid, "待领取的品种应锁定且只领取一次");
  Check(bag.Offer(Id::Ashwater) && bag.Skip() && !bag.Skip() && bag.held().size() == 1,
        "有空位时也可放弃奖励");
  Check(bag.Offer(Id::BloodPotion) && bag.Take() == Result::Added && bag.Offer(Id::DuplicationPotion) &&
        bag.Take() == Result::Added && bag.full(), "默认三格，应允许同名副本和指定通用药水");
  const auto original = bag.held();
  Check(bag.Offer(Id::Ashwater) && bag.Take() == Result::Full && bag.Take(3) == Result::Invalid &&
        bag.pending() == Id::Ashwater && bag.Skip() && bag.held() == original,
        "满栏、越界或放弃不得改变已有药水");
  Check(bag.Offer(Id::SoldiersStew), "满栏仍应展示奖励");
  bag.canGainPotion = false;
  Check(bag.Take(1) == Result::Blocked && bag.held() == original && bag.pending() == Id::SoldiersStew,
        "确认时须重新检查添水且保留已有药水");
  bag.canGainPotion = true;
  Check(bag.Take(1) == Result::Replaced && !bag.pending() &&
        bag.held() == std::vector<Id>{Id::BloodPotion, Id::SoldiersStew, Id::DuplicationPotion},
        "仅替换选中的栏位");
  PotionInventory consumed(iron);
  Check(consumed.Offer(Id::BloodPotion) && consumed.Take() == Result::Added &&
        !consumed.Consume(1) && consumed.Consume(0) && consumed.held().empty(),
        "战斗内消耗应只移除指定槽位");
}

void OutsideBattle() {
  PotionInventory bag(iron);
  for (auto id : {Id::Ashwater, Id::SpringTonic, Id::DewTonic}) {
    Check(bag.Offer(id) && bag.Take() == Result::Added, "局外用药准备失败");
  }
  Check(bag.Offer(Id::SunriseTonic), "满栏应允许待领");
  const auto original = bag.held();
  int hp = 10, maxHp = 70;
  Check(!bag.UseOutsideBattle(3, hp, maxHp) && !bag.UseOutsideBattle(0, hp, maxHp) &&
        hp == 10 && maxHp == 70, "越界或时机未明确的药水不能使用");
  for (int invalid : {-1, 0, 70, 71}) {
    hp = invalid;
    Check(!bag.UseOutsideBattle(1, hp, maxHp) && hp == invalid && maxHp == 70 &&
          bag.held() == original && bag.pending() == Id::SunriseTonic,
          "濒死、满血或非法生命值不得消耗药水或更改待领");
  }
  hp = 10;
  bag.canGainPotion = false;
  Check(bag.UseOutsideBattle(1, hp, maxHp) && hp == 22 && maxHp == 70 &&
        bag.held() == std::vector<Id>{Id::Ashwater, Id::DewTonic} &&
        bag.pending() == Id::SunriseTonic && bag.Take() == Result::Blocked,
        "添水仅阻止获得，成功使用应只移除指定槽位并保留待领");
  bag.canGainPotion = true;
  Check(bag.Take() == Result::Added && bag.UseOutsideBattle(1, hp, maxHp) && hp == 28 &&
        bag.UseOutsideBattle(1, hp, maxHp) && hp == 48 && !bag.UseOutsideBattle(1, hp, maxHp) &&
        bag.held() == std::vector<Id>{Id::Ashwater}, "治疗量、腾位后领取或使用后压槽错误");

  PotionInventory blood(iron);
  Check(blood.Offer(Id::BloodPotion) && blood.Take() == Result::Added, "鲜血药水准备失败");
  hp = 10;
  maxHp = 70;
  Check(blood.UseOutsideBattle(0, hp, maxHp) && hp == 24 && blood.held().empty(),
        "鲜血药水局外应按最大生命 20% 恢复并消耗");

  PotionInventory other(ronin);
  maxHp = std::numeric_limits<int>::max();
  hp = maxHp - 1;
  Check(other.GenerateWine() == Result::Added && other.Generate(Id::SunriseTonic) == Result::Added &&
        !other.UseOutsideBattle(0, hp, maxHp) && other.UseOutsideBattle(1, hp, maxHp) &&
        hp == std::numeric_limits<int>::max() && hp == maxHp && other.held() == std::vector<Id>{Id::BottleOfWine},
        "特殊药水不能局外使用；溢出治疗应封顶且不能整数回绕");
}

void Generation() {
  PotionInventory bag(ronin, 6), other(silent);
  Check(!bag.Offer(Id::BottleOfWine) && bag.Generate(Id::BottleOfWine) == Result::Invalid &&
        other.GenerateWine() == Result::Invalid && other.Generate(Id::FocusTincture) == Result::Invalid,
        "仅浪人佳酿可生成一瓶酒，专属药水不可跨角色");
  bag.canGainPotion = false;
  Check(!bag.Offer(Id::FocusTincture) && bag.GenerateWine() == Result::Blocked &&
        bag.Generate(Id::DistilledChaos) == Result::Blocked && bag.held().empty(), "添水应阻止新药水入栏");
  bag.canGainPotion = true;
  Check(bag.GenerateWine() == Result::Added && bag.held().front() == Id::BottleOfWine,
        "佳酿未生成一瓶酒");
  for (int i = 1; i < 6; ++i) {
    Check(!bag.full() && bag.Generate(Id::DistilledChaos) == Result::Added, "扩容后未使用实际容量");
  }
  const auto full = bag.held();
  Check(bag.full() && bag.GenerateWine() == Result::Full && bag.Generate(Id::RevivalPotion) == Result::Full &&
        bag.held() == full && !bag.pending() && !bag.Skip() && other.held().empty(),
        "战斗中满栏不生成、不等待替换、不影响另一玩家");
}
}  // namespace

int main() {
  try {
    Catalog();
    Rewards();
    OutsideBattle();
    Generation();
    std::cout << "[PASS] 药水设计目录、品质筛选、逐瓶领取、局外使用和满栏处理\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
