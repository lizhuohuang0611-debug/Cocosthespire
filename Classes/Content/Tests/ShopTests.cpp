/***************************************************************************
  文件名称：ShopTests.cpp
  功    能：验证商店相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 RelicPool、Shop 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>

#include "Content/Relics/RelicPool.h"
#include "Content/Shop.h"

namespace {
using namespace cts::content;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 PotionId，用于测试中的编号。
 ***************************************************************************/
using Id = PotionId;
constexpr auto iron = CardPool::Ironclad;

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
  类型名称：Random
  功    能：保存随机相关的values、边界、上一次。
  说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Random : cts::battle::DecisionRandom {
  std::vector<unsigned> values;
  std::vector<unsigned> bounds;
  bool last = false;

  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：处理过程中调用 Check。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "不能从空池取随机数");
    const auto i = bounds.size();
    bounds.push_back(count);
    if (i < values.size()) return values[i];
    return last ? count - 1 : 0;
  }
};

/***************************************************************************
  函数名称：Shelves
  功    能：货架。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateShop、Check、FindCardInfo。
 ***************************************************************************/
void Shelves() {
  for (auto hero : {iron, CardPool::Silent, CardPool::Ronin}) {
    for (bool duo : {false, true}) {
      for (int stage = 1; stage <= 4; ++stage) {
        for (bool last : {false, true}) {
          Random random;
          random.last = last;
          const auto stock = GenerateShop(hero, duo, stage, random);
          Check(stock.cards.size() == 6 && stock.potions.size() == 3,
                "个人货架缺货");
          std::set<cts::battle::CardDefinitionId> seen;
          for (std::size_t i = 0; i < stock.cards.size(); ++i) {
            const auto& slot = stock.cards[i];
            const auto* info = FindCardInfo(slot.card.definition);
            Check(info && info->CanPlayForm(slot.card.upgraded) &&
                      seen.insert(info->id).second && !slot.sold &&
                      slot.price > 0,
                  "发放未发布形态、重复定义或初始标价/状态错误");
            Check(slot.halfPriceCard == (i == (last ? 3 : 0)),
                  "只允许随机一张角色牌半价");
            Check(slot.card.upgraded ==
                      (!last && stage > 1 && info->CanPlayForm(true)),
                  "地图升级判定或可用形态错误");
            if (i < 4) {
              Check(info->pool == hero && info->IsCharacterReward(duo),
                    "角色牌跨池或忽略人数限制");
            } else {
              Check(info->pool == CardPool::Colorless &&
                        info->rarity ==
                            (i == 4 ? Rarity::Uncommon : Rarity::Rare),
                    "无色牌应固定罕见、稀有各一栏");
            }
          }
          PotionInventory bag(hero);
          std::set<Id> potions;
          constexpr Rarity rarities[] = {Rarity::Common, Rarity::Uncommon,
                                         Rarity::Rare};
          constexpr int prices[] = {50, 75, 100};
          for (std::size_t i = 0; i < stock.potions.size(); ++i) {
            const auto& slot = stock.potions[i];
            const auto* info = FindPotionInfo(slot.potion);
            const auto* definition = FindPotionBattleDefinition(
                static_cast<cts::battle::PotionDefinitionId>(slot.potion));
            Check(info && info->rarity == rarities[i] && definition &&
                      potions.insert(slot.potion).second && !slot.sold &&
                      slot.price ==
                          prices[i] + (last ? 1 : -1) * (prices[i] / 10) &&
                      bag.Offer(slot.potion) &&
                      bag.Take() == PotionResult::Added,
                  "药水各档一瓶、价格正确且可入栏");
          }
        }
      }
    }
  }
}

/***************************************************************************
  函数名称：Pricing
  功    能：定价。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateShop、Check、ShopPrice。
 ***************************************************************************/
void Pricing() {
  // 四次：品质、牌、升级、浮动；半价位；两次无色；三次：当档药水、浮动。
  Random random;
  random.values = {54, 0, 9, 6, 55, 0, 10, 18, 89, 0,  0, 0,  90, 0, 99,
                   30, 0, 0, 9, 0,  0, 10, 36, 0,  10, 0, 14, 0,  20};
  const auto stock = GenerateShop(iron, false, 2, random);
  const auto& cards = stock.cards;
  Check(cards.size() == 6 && cards[0].price == 85 && cards[1].price == 99 &&
            cards[2].price == 106 && cards[3].price == 165 &&
            cards[4].price == 124 && cards[5].price == 198,
        "品质权重、整数浮动、第二阶段升级临界或附价错误");
  Check(ShopPrice(cards[0].price, true, cards[0].halfPriceCard) == 21 &&
            ShopPrice(cards[4].price, true, cards[4].halfPriceCard) == 62,
        "应保留升级后原价，会员和指定半价只合并取整一次");
  Check(stock.potions.size() == 3 && stock.potions[0].price == 55 &&
            stock.potions[1].price == 82 && stock.potions[2].price == 110,
        "药水 10% 浮动上限应向下取整且不计会员");
  for (int stage : {3, 4}) {
    Random rolls;
    rolls.values = {0, 0, 19, 0, 0, 0, 20};
    const auto shop = GenerateShop(iron, true, stage, rolls);
    Check(shop.cards.size() == 6 && shop.cards[0].card.upgraded &&
              !shop.cards[1].card.upgraded,
          "第三和最终地图每张牌独立以 20% 概率升级");
  }
}

/***************************************************************************
  函数名称：PotionRolls
  功    能：药水随机抽取。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、RollPotion。
 ***************************************************************************/
void PotionRolls() {
  /***************************************************************************
    类型名称：Hero
    功    能：保存角色相关的候选池、普通、sizes。
    说    明：包含 pool、common、sizes 字段。
   ***************************************************************************/
  struct Hero {
    CardPool pool;
    Id common, uncommon, rare;
    std::vector<unsigned> sizes;
  };
  for (const auto& hero :
       {Hero{
            iron, Id::BloodPotion, Id::Ashwater, Id::SoldiersStew, {13, 12, 5}},
        Hero{CardPool::Silent,
             Id::PoisonPotion,
             Id::CunningPotion,
             Id::GhostInAJar,
             {13, 12, 5}},
        Hero{CardPool::Ronin,
             Id::FirePotion,
             Id::FocusTincture,
             Id::RevivalPotion,
             {12, 12, 4}}}) {
    Random fixed;
    Check(RollPotion(hero.pool, Rarity::Common, fixed) == hero.common &&
              RollPotion(hero.pool, Rarity::Uncommon, fixed) == hero.uncommon &&
              RollPotion(hero.pool, Rarity::Rare, fixed) == hero.rare &&
              fixed.bounds == hero.sizes,
          "指定品质不重抽档位或角色药水未入池");
    Random weighted;
    weighted.values = {64, 0, 65, 0, 89, 0, 90, 0, 99, 0};
    Check(RollPotion(hero.pool, std::nullopt, weighted) == hero.common &&
              RollPotion(hero.pool, std::nullopt, weighted) == hero.uncommon &&
              RollPotion(hero.pool, std::nullopt, weighted) == hero.uncommon &&
              RollPotion(hero.pool, std::nullopt, weighted) == hero.rare &&
              RollPotion(hero.pool, std::nullopt, weighted) == hero.rare,
          "随机补给按 65/25/10 独立抽取，允许重复");
  }
}

/***************************************************************************
  函数名称：Rejections
  功    能：拒绝。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateShop、Check、RollPotion。
 ***************************************************************************/
void Rejections() {
  Random none;
  for (auto pool : {CardPool::Colorless, CardPool::Special, CardPool::Event}) {
    const auto stock = GenerateShop(pool, false, 1, none);
    Check(stock.cards.empty() && stock.potions.empty() &&
              !RollPotion(pool, std::nullopt, none) &&
              !RollPotion(pool, Rarity::Common, none),
          "非角色池不能生成商店或药水");
  }
  for (auto rarity : {Rarity::Basic, Rarity::Ancient, Rarity::Special}) {
    Check(!RollPotion(iron, rarity, none), "指定非法品质不能回退到其他品质");
  }
  Check(GenerateShop(iron, false, 0, none).cards.empty() &&
            GenerateShop(iron, true, 5, none).cards.empty() &&
            none.bounds.empty(),
        "无效输入不应消耗随机数");
  Random invalid_tier;
  invalid_tier.values = {100};
  Random invalid_index;
  invalid_index.values = {5};
  Check(!RollPotion(iron, std::nullopt, invalid_tier) &&
            !RollPotion(iron, Rarity::Rare, invalid_index),
        "品质或品种随机下标越界应拒绝");

  Random baseline;
  Check(GenerateShop(iron, false, 1, baseline).cards.size() == 6,
        "有效随机流应成功供货");
  for (std::size_t i = 0; i < baseline.bounds.size(); ++i) {
    Random bad;
    bad.values.resize(i, 0);
    bad.values.push_back(baseline.bounds[i]);
    const auto stock = GenerateShop(iron, false, 1, bad);
    Check(stock.cards.empty() && stock.potions.empty() &&
              bad.bounds.size() == i + 1,
          "任一步随机下标越界须立即拒绝整批货架");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行商店相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    Shelves();
    Pricing();
    PotionRolls();
    Rejections();
    std::cout << "[PASS] 个人商店、卡牌升级与折扣、药水供给及非法随机下标\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
