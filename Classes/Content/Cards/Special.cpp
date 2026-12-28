/***************************************************************************
  文件名称：Special.cpp
  功    能：实现登记特殊卡牌及商人提供的卡牌。
  调用关系：由游戏内容模块编译，主要使用 Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责登记特殊卡牌及商人提供的卡牌。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"

namespace cts::content::cards {

/***************************************************************************
  函数名称：SpecialCards
  功    能：登记特殊卡牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 cards.Add、Enemy、Hit。
 ***************************************************************************/
void SpecialCards(Pool cards) {
  cards.Add(1, "巨石", Attack, Special, Enemy(1, {Hit(20)}),
            Enemy(1, {Hit(24)}));
  const auto shiv = [](int damage) {
    return Exhaust(
        Enemy(0, {PrimitiveEffectSpec{
                     TargetBinding::CommandTargets,
                     battle::RepeatedAttackSpec{
                         battle::RepeatSource::Shiv, damage, 0, {}, {}}}}));
  };
  cards.Add(2, "小刀", Attack, Special, shiv(4), shiv(6));

  // 巨龙和模具事件使用同一枚金币。抽后钩子仅授权其基础形态。
  auto coin = Exhaust(Self(2, {}));
  coin.energyOnDraw = 1;
  coin.afterDrawGeneration = true;
  cards.Add(3, "金币", Skill, Special, std::move(coin), std::nullopt);
  cards.Pending(4, "熔化金属", CardKind::Status, Special, kUnplayable,
                std::nullopt);
  cards.Pending(5, "灼伤", CardKind::Status, Special, kUnplayable,
                std::nullopt);
  // 美杜莎和蛇瞳共用状态牌。它可主动打出，不算技能，未打出则保留。
  auto temptation =
      Retain(Exhaust(Self(0, {Draw(3), Gain(battle::kPetrifyStatus, 1)})));
  temptation.afterDrawGeneration = true;
  temptation.battleOnly = true;
  cards.Add(6, "诱惑", CardKind::Status, Special, std::move(temptation),
            std::nullopt);
  auto bellCurse = Self(0, {});
  bellCurse.unplayable = true;
  bellCurse.deckBound = true;
  cards.Add(7, "铃铛的诅咒", CardKind::Curse, Special, std::move(bellCurse),
            std::nullopt);
  cards.entries.back().baseCost = kUnplayable;
  // 诅咒钥匙发放的永久诅咒；能从永久牌组删除，不进入奖励池。
  auto lingering = Self(0, {});
  lingering.unplayable = true;
  cards.Add(8, "残留诅咒", CardKind::Curse, Special, std::move(lingering),
            std::nullopt);
  cards.entries.back().baseCost = kUnplayable;
}

// T21 每阶单独登记，不使用普通升级布尔值。手牌、复制及存档均沿用已有定义 ID。
/***************************************************************************
  函数名称：MerchantCards
  功    能：登记商人卡牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 wave、bash。
 ***************************************************************************/
void MerchantCards(Pool cards) {
  const auto wave = [&](std::uint16_t number, const char* name, int amount) {
    cards.Add(number, name, Attack, Special,
              Enemy(1, {Block(amount), Hit(amount)}), std::nullopt);
  };
  wave(11, "超级铁斩波", 7);
  wave(12, "超级银斩波", 10);
  wave(13, "超级金斩波", 14);
  const auto bash = [&](std::uint16_t number, const char* name, int amount,
                        int stacks) {
    cards.Add(number, name, Attack, Special,
              Enemy(2, {Hit(amount), Give(battle::kVulnerableStatus, stacks)}),
              std::nullopt);
  };
  bash(21, "超级痛击", 10, 2);
  bash(22, "超级痛痛击", 14, 3);
  bash(23, "超级痛痛痛击", 18, 4);
}

}  // namespace cts::content::cards
