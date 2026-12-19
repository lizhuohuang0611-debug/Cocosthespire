#include <iostream>
#include <set>
#include <stdexcept>
#include <vector>

#include "Content/Relics/RelicPool.h"
#include "Content/Shop.h"

namespace {
using namespace cts::content;
using Id = PotionId;
constexpr auto iron = CardPool::Ironclad;

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct Random : cts::battle::DecisionRandom {
  std::vector<unsigned> values;
  std::vector<unsigned> bounds;
  bool last = false;

  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "不能从空池取随机数");
    const auto i = bounds.size();
    bounds.push_back(count);
    if (i < values.size()) return values[i];
    return last ? count - 1 : 0;
  }
};

void Shelves() {
  for (auto hero : {iron, CardPool::Silent, CardPool::Ronin}) {
    for (bool duo : {false, true}) {
      for (int stage = 1; stage <= 4; ++stage) {
        for (bool last : {false, true}) {
          Random random;
          random.last = last;
          const auto stock = GenerateShop(hero, duo, stage, random);
          Check(stock.cards.size() == 6 && stock.potions.size() == 3, "个人货架缺货");
          std::set<cts::battle::CardDefinitionId> seen;
          for (std::size_t i = 0; i < stock.cards.size(); ++i) {
            const auto& slot = stock.cards[i];
            const auto* info = FindCardInfo(slot.card.definition);
            Check(info && info->CanPlayForm(slot.card.upgraded) && seen.insert(info->id).second &&
                  !slot.sold && slot.price > 0, "发放未发布形态、重复定义或初始标价/状态错误");
            Check(slot.halfPriceCard == (i == (last ? 3 : 0)), "只允许随机一张角色牌半价");
            Check(slot.card.upgraded == (!last && stage > 1 && info->CanPlayForm(true)),
                  "地图升级判定或可用形态错误");
            if (i < 4) {
              Check(info->pool == hero && info->IsCharacterReward(duo), "角色牌跨池或忽略人数限制");
            } else {
              Check(info->pool == CardPool::Colorless && info->rarity == (i == 4 ? Rarity::Uncommon : Rarity::Rare),
                    "无色牌应固定罕见、稀有各一栏");
            }
          }
          PotionInventory bag(hero);
          std::set<Id> potions;
          for (const auto& slot : stock.potions) {
            const auto* info = FindPotionInfo(slot.potion);
            Check(info && info->rarity && info->outsideBattleHeal > 0 &&
                  potions.insert(slot.potion).second && !slot.sold && slot.price > 0 &&
                  bag.Offer(slot.potion) && bag.Take() == PotionResult::Added,
                  "药水应互异、可入栏且实际可用");
          }
          Check(potions == std::set<Id>{Id::DewTonic, Id::SpringTonic, Id::SunriseTonic},
                "不能出售只有目录、特殊来源或未定品质的药水");
        }
      }
    }
  }
}

void Pricing() {
  // 四次：品质、牌、升级、浮动；半价位；两次无色；三次：品质、药水、浮动。
  Random random;
  random.values = {54, 0, 9, 6, 55, 0, 10, 18, 89, 0, 0, 0, 90, 0, 99, 30,
                   0, 0, 9, 0, 0, 10, 36, 59, 0, 8, 29, 0, 12, 9, 0, 18};
  const auto stock = GenerateShop(iron, false, 2, random);
  const auto& cards = stock.cards;
  Check(cards.size() == 6 && cards[0].price == 85 && cards[1].price == 99 &&
        cards[2].price == 106 && cards[3].price == 165 && cards[4].price == 124 && cards[5].price == 198,
        "品质权重、整数浮动、第二阶段升级临界或附价错误");
  Check(ShopPrice(cards[0].price, true, cards[0].halfPriceCard) == 21 &&
        ShopPrice(cards[4].price, true, cards[4].halfPriceCard) == 62,
        "应保留升级后原价，会员和指定半价只合并取整一次");
  Check(stock.potions.size() == 3 && stock.potions[0].price == 44 &&
        stock.potions[1].price == 66 && stock.potions[2].price == 99,
        "药水售出同一品种前就应从本店抽取池中移除，浮动价不计会员");
  for (int stage : {3, 4}) {
    Random rolls;
    rolls.values = {0, 0, 19, 0, 0, 0, 20};
    const auto shop = GenerateShop(iron, true, stage, rolls);
    Check(shop.cards.size() == 6 && shop.cards[0].card.upgraded && !shop.cards[1].card.upgraded,
          "第三和最终地图每张牌独立以 20% 概率升级");
  }
}

void PotionRolls() {
  for (auto hero : {iron, CardPool::Silent, CardPool::Ronin}) {
    Random fixed;
    Check(RollPotion(hero, Rarity::Common, fixed) == Id::DewTonic &&
          RollPotion(hero, Rarity::Uncommon, fixed) == Id::SpringTonic &&
          RollPotion(hero, Rarity::Rare, fixed) == Id::SunriseTonic &&
          fixed.bounds == std::vector<unsigned>{1, 1, 1}, "指定品质不重抽档位或混入未开放的角色药水");
    Random weighted;
    weighted.values = {59, 0, 60, 0, 89, 0, 90, 0};
    Check(RollPotion(hero, std::nullopt, weighted) == Id::DewTonic &&
          RollPotion(hero, std::nullopt, weighted) == Id::SpringTonic &&
          RollPotion(hero, std::nullopt, weighted) == Id::SpringTonic &&
          RollPotion(hero, std::nullopt, weighted) == Id::SunriseTonic,
          "随机补给应按试玩权重独立抽取，两次奖励允许重复");
  }
}

void Rejections() {
  Random none;
  for (auto pool : {CardPool::Colorless, CardPool::Special, CardPool::Event}) {
    const auto stock = GenerateShop(pool, false, 1, none);
    Check(stock.cards.empty() && stock.potions.empty() && !RollPotion(pool, std::nullopt, none) &&
          !RollPotion(pool, Rarity::Common, none), "非角色池不能生成商店或药水");
  }
  for (auto rarity : {Rarity::Basic, Rarity::Ancient, Rarity::Special}) {
    Check(!RollPotion(iron, rarity, none), "指定非法品质不能回退到其他品质");
  }
  Check(GenerateShop(iron, false, 0, none).cards.empty() && GenerateShop(iron, true, 5, none).cards.empty() &&
        none.bounds.empty(), "无效输入不应消耗随机数");
  Random invalid;
  invalid.values = {100, 1};
  Check(!RollPotion(iron, std::nullopt, invalid) && !RollPotion(iron, Rarity::Rare, invalid),
        "品质或品种随机下标越界应拒绝");

  Random baseline;
  Check(GenerateShop(iron, false, 1, baseline).cards.size() == 6, "有效随机流应成功供货");
  for (std::size_t i = 0; i < baseline.bounds.size(); ++i) {
    Random bad;
    bad.values.resize(i, 0);
    bad.values.push_back(baseline.bounds[i]);
    const auto stock = GenerateShop(iron, false, 1, bad);
    Check(stock.cards.empty() && stock.potions.empty() && bad.bounds.size() == i + 1,
          "任一步随机下标越界须立即拒绝整批货架");
  }
}
}  // namespace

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
