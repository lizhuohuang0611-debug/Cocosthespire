/***************************************************************************
  文件名称：Shop.h
  功    能：声明用于生成商店卡牌、药水及交易记录的接口和数据类型。
  调用关系：AdventureResources、AdventureSave、ShopTests 引用本文件的声明，
            主要使用 PotionCatalog 中的声明。
  说    明：具体实现位于 Shop.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_

#include <optional>
#include <vector>

#include "Content/Potions/PotionCatalog.h"

namespace cts::content {

/***************************************************************************
  类型名称：ShopCardSlot
  功    能：描述商店中的卡牌商品。
  说    明：记录当前售价及售出状态，半价标记用于区分折扣牌。
 ***************************************************************************/
struct ShopCardSlot {
  battle::DeckEntry card;
  int price =
      0;  // 已计入升级的原价，交易时用 ShopPrice 合并两类折扣，只取整一次。
  bool sold = false;
  bool halfPriceCard = false;
};

/***************************************************************************
  类型名称：ShopPotionSlot
  功    能：描述商店中的药水商品。
  说    明：按槽位记录售价和售出状态，供购买时核对库存。
 ***************************************************************************/
struct ShopPotionSlot {
  PotionId potion;
  int price = 0;
  bool sold = false;
};

/***************************************************************************
  类型名称：ShopStock
  功    能：保存当前商店的商品列表。
  说    明：卡牌与药水分别管理槽位，购买后更新对应商品的状态。
 ***************************************************************************/
struct ShopStock {
  std::vector<ShopCardSlot> cards;
  std::vector<ShopPotionSlot> potions;
};

// 每店每人生成一次。前四栏为角色牌，随后是罕见、稀有无色牌；药水每档一瓶。
// 非法角色、地图（1～4 以外）、随机下标或供货不足时返回空货架，不展示部分结果。
/***************************************************************************
  函数名称：GenerateShop
  功    能：计算商店库存中的生成商店。
  输入参数：character：角色定义编号；multiplayer：是否为联机模式；stage：当前章节；
            random：用于候选抽取的随机源。
  返 回 值：当前房间商品清单。
  说    明：用于游戏内容中的生成商店卡牌、药水及交易记录。
 ***************************************************************************/
ShopStock GenerateShop(CardPool character, bool multiplayer, int stage,
                       battle::DecisionRandom& random);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_SHOP_H_
