#include "Content/Cards/Definitions.h"

namespace cts::content::cards {

void SpecialCards(Pool cards) {
  // 巨石和小刀本身可结算；生成它们的角色牌仍需核心创建战斗实例。
  cards.Add(1, "巨石", Attack, Special, Enemy(1, {Hit(20)}), Enemy(1, {Hit(24)}));
  cards.Add(2, "小刀", Attack, Special, Exhaust(Enemy(0, {Hit(4)})),
            Exhaust(Enemy(0, {Hit(6)})));

  // 巨龙及首领遗物带入的牌。未给出升级形态时不补造升级数值。
  cards.Pending(3, "金币", Skill, Special, 0, std::nullopt);
  cards.Pending(4, "熔化金属", CardKind::Status, Special, kUnplayable, std::nullopt);
  cards.Pending(5, "灼伤", CardKind::Status, Special, kUnplayable, std::nullopt);
  cards.Pending(6, "直视", Skill, Special, 0, std::nullopt);
  cards.Pending(7, "铃铛的诅咒", CardKind::Curse, Special, std::nullopt, std::nullopt);
}

}  // namespace cts::content::cards
