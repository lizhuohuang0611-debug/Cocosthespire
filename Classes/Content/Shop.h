#ifndef COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_

#include <optional>
#include <vector>

#include "Content/Potions/PotionCatalog.h"

namespace cts::content {

struct ShopCardSlot {
  battle::DeckEntry card;
  int price =
      0;  // 已计入升级的原价，交易时用 ShopPrice 合并两类折扣，只取整一次。
  bool sold = false;
  bool halfPriceCard = false;
};

struct ShopPotionSlot {
  PotionId potion;
  int price = 0;
  bool sold = false;
};

struct ShopStock {
  std::vector<ShopCardSlot> cards;
  std::vector<ShopPotionSlot> potions;
};

// 每店每人生成一次。前四栏为角色牌，随后是罕见、稀有无色牌；药水每档一瓶。
// 非法角色、地图（1～4 以外）、随机下标或供货不足时返回空货架，不展示部分结果。
ShopStock GenerateShop(CardPool character, bool multiplayer, int stage,
                       battle::DecisionRandom& random);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_
