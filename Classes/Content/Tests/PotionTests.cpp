/***************************************************************************
  文件名称：PotionTests.cpp
  功    能：验证药水相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 PotionCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "Content/Potions/PotionCatalog.h"

namespace {
using namespace cts::content;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 PotionId，用于测试中的编号。
 ***************************************************************************/
using Id = PotionId;
/***************************************************************************
  类型名称：Result
  功    能：为结果定义类型别名。
  说    明：对应 PotionResult，用于测试中的结果。
 ***************************************************************************/
using Result = PotionResult;
constexpr auto iron = CardPool::Ironclad;
constexpr auto silent = CardPool::Silent;
constexpr auto ronin = CardPool::Ronin;

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Ref
  功    能：获取引用信息。
  输入参数：id：待定位的编号。
  返 回 值：药水定义编号。
  说    明：以 static_cast<cts::battle::PotionDefinitionId>(id) 为依据。
 ***************************************************************************/
cts::battle::PotionDefinitionId Ref(Id id) {
  return static_cast<cts::battle::PotionDefinitionId>(id);
}

/***************************************************************************
  函数名称：Catalog
  功    能：目录。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PotionCatalog、Check、FindPotionInfo。
 ***************************************************************************/
void Catalog() {
  std::set<Id> ids, outside, aid;
  std::set<std::string_view> names;
  for (const auto& info : PotionCatalog()) {
    Check(ids.insert(info.id).second && names.insert(info.name).second &&
              !info.name.empty() && !info.effect.empty() &&
              FindPotionInfo(info.id) == &info && !info.legacy,
          "正式目录有重复编号、名称或旧档品种");
    const auto* definition = FindPotionBattleDefinition(Ref(info.id));
    Check(definition && definition->id == Ref(info.id), "正式药水缺少战斗定义");
    Check(info.CanUseInBattle() == (info.id != Id::RevivalPotion) &&
              definition->revivalPercent ==
                  (info.id == Id::RevivalPotion ? 25 : 0),
          "复生应单独作为被动药水");
    if (info.CanUseOutsideBattle()) outside.insert(info.id);
    if (definition->canAid) aid.insert(info.id);
  }
  Check(ids.size() == 35 && !FindPotionInfo(Id{}) &&
            !FindPotionInfo(static_cast<Id>(999)),
        "药水目录数量或无效编号处理错误");
  Check(
      outside == std::set<Id>{Id::BloodPotion, Id::FruitJuice, Id::ChaosPotion},
      "局外白名单错误");
  Check(aid == std::set<Id>{Id::BlockPotion, Id::EnergyPotion, Id::SwiftPotion,
                            Id::StrengthPotion, Id::DexterityPotion,
                            Id::RegenerationPotion, Id::MutagenicOil,
                            Id::SolidificationPotion, Id::RecoveryPotion,
                            Id::IronHeartPotion},
        "队友援助白名单错误");
  constexpr Rarity tiers[] = {Rarity::Common, Rarity::Uncommon, Rarity::Rare};
  constexpr std::size_t shared[] = {12, 11, 4};
  for (std::size_t i = 0; i < 3; ++i) {
    for (auto hero : {iron, silent, ronin}) {
      const auto pool = PotionCandidates(hero, tiers[i]);
      std::size_t common = 0;
      for (const auto id : pool) {
        const auto* info = FindPotionInfo(id);
        Check(info && info->rarity == tiers[i] &&
                  (!info->character || info->character == hero),
              "指定档不允许跨档或跨角色");
        if (!info->character) ++common;
      }
      Check(common == shared[i] &&
                pool.size() == shared[i] + (hero != ronin || i == 1 ? 1u : 0u),
            "常规品质池数量错误");
    }
    Check(PotionCandidates(CardPool::Colorless, tiers[i]).empty() &&
              PotionCandidates(CardPool::Special, tiers[i]).empty(),
          "非角色不能领取通用药水");
  }
  const auto* wine = FindPotionInfo(Id::BottleOfWine);
  const auto* focus = FindPotionInfo(Id::FocusTincture);
  Check(wine && wine->character == ronin && wine->rarity == Rarity::Special &&
            focus && focus->character == ronin &&
            focus->rarity == Rarity::Uncommon &&
            PotionCandidates(ronin, Rarity::Special).empty(),
        "一瓶酒仅限特殊生成；专注酊剂正常入池");
  for (const auto id : {Id::DewTonic, Id::SpringTonic, Id::SunriseTonic}) {
    const auto* info = FindPotionInfo(id);
    Check(info && info->legacy && info->CanUseOutsideBattle() &&
              !FindPotionBattleDefinition(Ref(id)) && ids.count(id) == 0,
          "试玩药水必须兼容旧存档但不入正式目录");
  }
}

/***************************************************************************
  函数名称：Rewards
  功    能：奖励。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、bag.Offer、bag.Skip。
 ***************************************************************************/
void Rewards() {
  PotionInventory bag(iron);
  Check(!bag.Offer(Id{}) && !bag.Offer(Id::PoisonPotion) && !bag.Skip() &&
            bag.Take() == Result::Invalid,
        "非法或跨角色发放不应留下待领记录");
  Check(bag.Offer(Id::BloodPotion) && !bag.Offer(Id::Ashwater) &&
            bag.Take(0) == Result::Invalid &&
            bag.pending() == Id::BloodPotion && bag.Take() == Result::Added &&
            !bag.pending() && bag.Take() == Result::Invalid,
        "待领取的品种应锁定且只领取一次");
  Check(bag.Offer(Id::Ashwater) && bag.Skip() && !bag.Skip() &&
            bag.held().size() == 1,
        "有空位时也可放弃奖励");
  Check(bag.Offer(Id::BloodPotion) && bag.Take() == Result::Added &&
            bag.Offer(Id::DuplicationPotion) && bag.Take() == Result::Added &&
            bag.full(),
        "默认三格，应允许同名副本和指定通用药水");
  const auto original = bag.held();
  Check(bag.Offer(Id::Ashwater) && bag.Take() == Result::Full &&
            bag.Take(3) == Result::Invalid && bag.pending() == Id::Ashwater &&
            bag.Skip() && bag.held() == original,
        "满栏、越界或放弃不得改变已有药水");
  Check(bag.Offer(Id::SoldiersStew), "满栏仍应展示奖励");
  bag.canGainPotion = false;
  Check(bag.Take(1) == Result::Blocked && bag.held() == original &&
            bag.pending() == Id::SoldiersStew,
        "确认时须重新检查添水且保留已有药水");
  bag.canGainPotion = true;
  Check(bag.Take(1) == Result::Replaced && !bag.pending() &&
            bag.held() == std::vector<Id>{Id::BloodPotion, Id::SoldiersStew,
                                          Id::DuplicationPotion},
        "仅替换选中的栏位");
  PotionInventory consumed(iron);
  Check(consumed.Offer(Id::BloodPotion) && consumed.Take() == Result::Added &&
            !consumed.Consume(1) && consumed.Consume(0) &&
            consumed.held().empty(),
        "战斗内消耗应只移除指定槽位");
}

/***************************************************************************
  函数名称：OutsideBattle
  功    能：外部战斗。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、bag.OfferSaved、bag.Take。
 ***************************************************************************/
void OutsideBattle() {
  PotionInventory bag(iron);
  for (auto id : {Id::Ashwater, Id::SpringTonic, Id::DewTonic}) {
    Check(bag.OfferSaved(id) && bag.Take() == Result::Added,
          "局外用药准备失败");
  }
  Check(!bag.Offer(Id::SunriseTonic) && bag.OfferSaved(Id::SunriseTonic),
        "仅允许旧存档待领饮品");
  const auto original = bag.held();
  int hp = 10, maxHp = 70;
  Check(!bag.UseOutsideBattle(3, hp, maxHp) &&
            !bag.UseOutsideBattle(0, hp, maxHp) && hp == 10 && maxHp == 70,
        "越界或时机未明确的药水不能使用");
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
  Check(bag.Take() == Result::Added && bag.UseOutsideBattle(1, hp, maxHp) &&
            hp == 28 && bag.UseOutsideBattle(1, hp, maxHp) && hp == 48 &&
            !bag.UseOutsideBattle(1, hp, maxHp) &&
            bag.held() == std::vector<Id>{Id::Ashwater},
        "治疗量、腾位后领取或使用后压槽错误");

  PotionInventory blood(iron);
  Check(blood.Offer(Id::BloodPotion) && blood.Take() == Result::Added,
        "鲜血药水准备失败");
  hp = 10;
  maxHp = 70;
  Check(
      blood.UseOutsideBattle(0, hp, maxHp) && hp == 24 && blood.held().empty(),
      "鲜血药水局外应按最大生命 20% 恢复并消耗");

  PotionInventory other(ronin);
  maxHp = std::numeric_limits<int>::max();
  hp = maxHp - 1;
  Check(other.GenerateWine() == Result::Added &&
            other.Generate(Id::SunriseTonic) == Result::Invalid &&
            other.OfferSaved(Id::SunriseTonic) &&
            other.Take() == Result::Added &&
            !other.UseOutsideBattle(0, hp, maxHp) &&
            other.UseOutsideBattle(1, hp, maxHp) &&
            hp == std::numeric_limits<int>::max() && hp == maxHp &&
            other.held() == std::vector<Id>{Id::BottleOfWine},
        "特殊药水不能局外使用；旧治疗应封顶且不能整数回绕");
  Check(other.Generate(Id::FruitJuice) == Result::Added &&
            !other.UseOutsideBattle(1, hp, maxHp),
        "整数上限未提升时不消耗果汁");
  hp = maxHp = 70;
  Check(other.UseOutsideBattle(1, hp, maxHp) && hp == 75 && maxHp == 75 &&
            other.Generate(Id::FruitJuice) == Result::Added &&
            other.UseOutsideBattle(1, hp, maxHp, nullptr, true) && hp == 85 &&
            maxHp == 85 && other.held().size() == 1,
        "果汁满血也可用且可被树皮加倍");
}

/***************************************************************************
  类型名称：Refills
  功    能：保存补充相关的边界、失败位于。
  说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Refills : cts::battle::DecisionRandom {
  std::vector<unsigned> bounds;
  unsigned failAt = 0;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：覆写基类的 uniformIndex 接口。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    bounds.push_back(count);
    return bounds.size() == failAt ? count : 0;
  }
};

/***************************************************************************
  函数名称：ChaosAndRevival
  功    能：混沌与复活。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、bag.GenerateWine、bag.Generate。
 ***************************************************************************/
void ChaosAndRevival() {
  PotionInventory bag(ronin, 4);
  Check(bag.GenerateWine() == Result::Added &&
            bag.Generate(Id::ChaosPotion) == Result::Added &&
            bag.Offer(Id::FocusTincture),
        "续补测试准备失败");
  const auto original = bag.held();
  int hp = 70, maxHp = 70;
  Refills random;
  bag.canGainPotion = false;
  Check(!bag.UseOutsideBattle(1, hp, maxHp, &random) &&
            bag.held() == original && random.bounds.empty(),
        "添水应在消耗或抽取前阻止混沌药水");
  bag.canGainPotion = true;
  random.failAt = 4;
  Check(!bag.UseOutsideBattle(1, hp, maxHp, &random) &&
            bag.held() == original && bag.pending() == Id::FocusTincture,
        "随机源失败不得留下部分补给");
  random.bounds.clear();
  random.failAt = 0;
  Check(bag.UseOutsideBattle(1, hp, maxHp, &random, true) &&
            bag.held() == std::vector<Id>{Id::BottleOfWine, Id::FirePotion,
                                          Id::FirePotion, Id::FirePotion} &&
            bag.pending() == Id::FocusTincture && hp == 70 && maxHp == 70 &&
            random.bounds == std::vector<unsigned>{100, 12, 100, 12, 100, 12},
        "混沌药水补满当前容量、允许重复、保留待领且不受树皮翻倍");
  Check(bag.ReplaceBattleContents({Ref(Id::FruitJuice), Ref(Id::ChaosPotion),
                                   Ref(Id::RevivalPotion),
                                   Ref(Id::RevivalPotion)}) &&
            !bag.ReplaceBattleContents({Ref(Id::BloodPotion)}) &&
            !bag.ReplaceBattleContents(
                {Ref(Id::RevivalPotion), Ref(Id::RevivalPotion),
                 Ref(Id::RevivalPotion), Ref(Id::RevivalPotion),
                 Ref(Id::RevivalPotion)}),
        "仅接受容量内且角色可持有的战斗同步库存");
  random.bounds.clear();
  Check(bag.UseOutsideBattle(1, hp, maxHp, &random) &&
            random.bounds == std::vector<unsigned>{100, 12},
        "满栏消耗混沌后只能生成 1 瓶");
  Check(bag.ReviveOutsideBattle(70, false) == 17 &&
            bag.ReviveOutsideBattle(3, true) == 1 &&
            bag.ReviveOutsideBattle(80, false) == 0 &&
            bag.held() == std::vector<Id>{Id::FruitJuice, Id::FirePotion},
        "复生逐瓶触发并向下取整至少为 1，不触碰其他栏位");
}

/***************************************************************************
  函数名称：Generation
  功    能：生成。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、bag.Offer、bag.Generate。
 ***************************************************************************/
void Generation() {
  PotionInventory bag(ronin, 6), other(silent);
  Check(!bag.Offer(Id::BottleOfWine) &&
            bag.Generate(Id::BottleOfWine) == Result::Invalid &&
            other.GenerateWine() == Result::Invalid &&
            other.Generate(Id::FocusTincture) == Result::Invalid,
        "仅浪人佳酿可生成一瓶酒，专属药水不可跨角色");
  bag.canGainPotion = false;
  Check(!bag.Offer(Id::FocusTincture) &&
            bag.GenerateWine() == Result::Blocked &&
            bag.Generate(Id::DistilledChaos) == Result::Blocked &&
            bag.held().empty(),
        "添水应阻止新药水入栏");
  bag.canGainPotion = true;
  Check(bag.GenerateWine() == Result::Added &&
            bag.held().front() == Id::BottleOfWine,
        "佳酿未生成一瓶酒");
  for (int i = 1; i < 6; ++i) {
    Check(!bag.full() && bag.Generate(Id::DistilledChaos) == Result::Added,
          "扩容后未使用实际容量");
  }
  const auto full = bag.held();
  Check(bag.full() && bag.GenerateWine() == Result::Full &&
            bag.Generate(Id::RevivalPotion) == Result::Full &&
            bag.held() == full && !bag.pending() && !bag.Skip() &&
            other.held().empty(),
        "战斗中满栏不生成、不等待替换、不影响另一玩家");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行药水相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    Catalog();
    Rewards();
    OutsideBattle();
    ChaosAndRevival();
    Generation();
    std::cout
        << "[PASS] 药水设计目录、品质筛选、逐瓶领取、局外使用和满栏处理\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
