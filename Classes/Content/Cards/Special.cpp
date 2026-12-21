#include "Content/Cards/Definitions.h"

namespace cts::content::cards {

void SpecialCards(Pool cards) {
  cards.Add(1, "巨石", Attack, Special, Enemy(1, {Hit(20)}), Enemy(1, {Hit(24)}));
  const auto shiv = [](int damage) {
    return Exhaust(Enemy(0, {PrimitiveEffectSpec{TargetBinding::CommandTargets,
        battle::RepeatedAttackSpec{battle::RepeatSource::Shiv, damage, 0, {}, {}}}}));
  };
  cards.Add(2, "小刀", Attack, Special, shiv(4), shiv(6));

  // 巨龙及首领遗物带入的牌。未给出升级形态时不补造升级数值。
  cards.Add(3, "金币", Skill, Special, Exhaust(Self(0, {Energy(2)})), std::nullopt);
  cards.Pending(4, "熔化金属", CardKind::Status, Special, kUnplayable, std::nullopt);
  cards.Pending(5, "灼伤", CardKind::Status, Special, kUnplayable, std::nullopt);
  // 美杜莎与蛇瞳共用同一牌面：未打出时保留，只有打出才获得石化。
  auto gaze = Retain(Exhaust(Self(0, {Draw(3), Gain(battle::kPetrifyStatus, 1)})));
  gaze.afterDrawGeneration = true;
  cards.Add(6, "直视", Skill, Special, std::move(gaze), std::nullopt);
  cards.Pending(7, "铃铛的诅咒", CardKind::Curse, Special, std::nullopt, std::nullopt);
}

// T21 每阶单独登记，不使用普通升级布尔值。手牌、复制及存档均沿用已有定义 ID。
void MerchantCards(Pool cards) {
  const auto wave = [&](std::uint16_t number, const char* name, int amount) {
    cards.Add(number, name, Attack, Special, Enemy(1, {Block(amount), Hit(amount)}), std::nullopt);
  };
  wave(11, "超级铁斩波", 7);
  wave(12, "超级银斩波", 10);
  wave(13, "超级金斩波", 14);
  const auto bash = [&](std::uint16_t number, const char* name, int amount, int stacks) {
    cards.Add(number, name, Attack, Special,
              Enemy(2, {Hit(amount), Give(battle::kVulnerableStatus, stacks)}), std::nullopt);
  };
  bash(21, "超级痛击", 10, 2);
  bash(22, "超级痛痛击", 14, 3);
  bash(23, "超级痛痛痛击", 18, 4);
}

}  // namespace cts::content::cards
