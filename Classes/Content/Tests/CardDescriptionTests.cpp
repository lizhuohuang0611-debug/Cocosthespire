#include <iostream>
#include <stdexcept>
#include <string>
#include <variant>

#include "Content/CardDescriptions.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

void Expect(CardPool pool, std::uint16_t number, bool upgraded, const std::string& expected) {
  const auto id = CardId(pool, number);
  const auto text = DescribeCard(id, upgraded);
  Check(text == expected, "卡牌 " + std::to_string(static_cast<unsigned>(id)) +
        (upgraded ? "+" : "") + " 说明不符：" + text);
}

void CheckCatalog() {
  int forms = 0, dynamic = 0, choices = 0;
  for (const auto& card : CardCatalog()) {
    for (bool up : {false, true}) {
      const auto text = DescribeCard(DeckEntry{card.id, up});
      const auto label = std::string(card.name) + (up ? "+：" : "：") + text;
      if (!card.CanPlayForm(up)) {
        Check(text == (card.playable ? "此牌没有升级形态" : "此牌尚未开放") &&
              DescribeCardChoice(card.id, up).empty(), label);
        continue;
      }
      ++forms;
      const auto& form = up ? *card.playable->upgraded : card.playable->base;
      Check(!text.empty() && text == DescribeCard(card.id, up) &&
            text != "保留。" && text != "本牌消耗。" && text != "保留。本牌消耗。", label);
      for (const auto* bad : {"层状态", "未知", "效果见", "未开放", "没有升级形态", "选择一张牌", "\n"}) {
        Check(text.find(bad) == std::string::npos, label);
      }
      Check((text.find("保留。") != std::string::npos) == form.retain, label);
      Check((text.find("本牌消耗。") != std::string::npos) == form.exhaustOnPlay, label);
      bool hasRule = false;
      std::size_t groups = 0;
      for (const auto& effect : form.effects) {
        const auto* p = std::get_if<PrimitiveEffectSpec>(&effect);
        if (!p) {
          hasRule = true;
          continue;
        }
        if (const auto* status = std::get_if<ApplyStatusSpec>(&p->effect)) {
          auto name = StatusName(status->status);
          if (status->status == kTemporaryStrengthStatus || status->status == kTemporaryDexterityStatus) {
            Check(text.find("本回合") != std::string::npos, label);
            name = status->status == kTemporaryStrengthStatus ? "力量" : "敏捷";
          }
          Check(text.find(name) != std::string::npos, label);
        }
        if (std::holds_alternative<RequestChoiceSpec>(p->effect)) {
          const auto prompt = DescribeCardChoice(card.id, up, groups++);
          Check(!prompt.empty() && text.find(prompt) != std::string::npos, label);
          ++choices;
        }
      }
      Check(DescribeCardChoice(card.id, up, groups).empty(), label);
      if (hasRule) ++dynamic;
    }
  }
  Check(forms > 0 && dynamic > 0 && choices > 0, "缺少实装形态或规则样例");
  std::cout << "[PASS] " << forms << " forms, " << dynamic << " dynamic forms, "
            << choices << " choice steps\n";
}

void CheckCards() {
  constexpr auto i = CardPool::Ironclad, s = CardPool::Silent, r = CardPool::Ronin;
  constexpr auto c = CardPool::Colorless;
  Expect(i, 3, false, "造成8点伤害。给予目标2层易伤。");
  Expect(i, 105, false, "造成9点伤害。从弃牌堆选1张牌放到抽牌堆顶。");
  Expect(i, 107, true, "造成14点伤害。使目标的易伤层数翻倍。本牌消耗。");
  Expect(i, 111, true, "攻击4次，每次对随机敌人造成3点伤害。");
  Expect(i, 205, false, "造成5点伤害2次。你获得3点力量。目标获得1点力量。");
  Expect(i, 208, true, "造成9点伤害。抽1张牌。每抽到攻击牌就再抽1张，直到手牌满或抽到非攻击牌。");
  Expect(i, 301, false, "对所有敌人造成2点伤害4次。");
  Expect(i, 402, true, "指定队友获得7点力量。");
  Expect(s, 4, false, "获得8点格挡。选1张手牌弃置。");
  Expect(s, 117, false, "所有敌人本回合失去6点力量。本牌消耗。");
  Expect(s, 118, true, "抽2张牌。分2次，每次选1张手牌弃置。");
  Expect(s, 119, true, "保留。给予目标10层中毒。");
  Expect(s, 214, false, "重复3次，每次给予随机敌人3层中毒。");
  Expect(s, 215, true, "若目标已中毒，再给予其12层中毒。");
  Expect(s, 217, false, "抽1张牌。若抽到技能牌，获得3点格挡。");
  Expect(s, 403, false, "保留。指定队友本回合获得6点敏捷。");
  Expect(r, 3, false, "你获得2点专注。");
  Expect(r, 4, false, "获得7点格挡。选1张手牌放到抽牌堆顶。");
  Expect(r, 105, false, "造成3点伤害2次。选1张手牌放到抽牌堆顶。");
  Expect(r, 105, true, "造成5点伤害2次。选1张手牌放到抽牌堆顶。");
  Expect(r, 107, false, "若你没有专注，造成11点伤害。");
  Expect(r, 107, true, "若你没有专注，造成15点伤害。");
  Expect(r, 109, false, "造成4点伤害。对所有敌人造成3点伤害。");
  Expect(r, 110, false, "造成6点伤害。目标本回合失去2点力量。");
  Expect(r, 207, false, "造成3点伤害2次。若目标仍存活且有撕裂，抽1张牌。");
  Expect(r, 207, true, "造成4点伤害2次。若目标仍存活且有撕裂，抽2张牌。");
  Expect(r, 216, true, "移除自身2层脆弱。移除自身2层易伤。获得10点格挡。");
  Expect(r, 306, false, "抽2张牌。本次抽到的牌每有1点费用，获得1点能量。");
  Expect(c, 10, true, "保留。选至多5张手牌消耗。本牌消耗。");
  Expect(c, 18, true, "抽2张牌。选1张手牌放到抽牌堆顶。");
  Expect(c, 20, false, "给予目标2层虚弱。");
  Expect(c, 20, true, "给予所有敌人2层虚弱。");
  Expect(c, 41, false, "造成8点伤害。对其余敌人造成8点伤害。");
  Expect(c, 68, true, "保留。抽牌直到手牌满。本牌消耗。");
  Expect(CardPool::Event, 13, false, "获得14点格挡。造成14点伤害。");
  Expect(CardPool::Event, 23, false, "造成18点伤害。给予目标4层易伤。");
  Expect(CardPool::Event, 11, true, "此牌没有升级形态");
  Expect(CardPool::Special, 3, true, "此牌没有升级形态");
  // C 的公共基线可能还未发布这批历史牌，发布后两组构建使用相同的说明测试。
  if (FindCardInfo(CardId(i, 108))->CanPlayForm(true)) {
    Expect(i, 108, true, "造成6点伤害。每张打击类牌使伤害增加3点，含本牌和消耗堆。");
  }
  if (FindCardInfo(CardId(i, 210))->CanPlayForm(true)) {
    Expect(i, 210, true, "造成5点伤害。若你本回合失去过生命，再攻击2次，每次造成5点伤害。");
  }
  if (FindCardInfo(CardId(i, 220))->CanPlayForm(false)) {
    Expect(i, 220, false, "获得8点格挡。若你本回合消耗过牌，再获得8点格挡。");
  }
  if (FindCardInfo(CardId(s, 206))->CanPlayForm(true)) {
    Expect(s, 206, true, "造成11点伤害。本回合你每弃1张牌，此牌伤害增加5点。");
  }
  if (FindCardInfo(CardId(s, 303))->CanPlayForm(false)) {
    Expect(s, 303, false, "造成1点伤害。本场战斗中，你每抽1张牌，此牌伤害增加1点。");
  }
  Check(DescribeCard(CardDefinitionId{}) == "未知卡牌", "未知 ID 不能借用其他卡牌说明");
  Check(DescribeCardChoice(CardId(s, 118), true, 0) == "选1张手牌弃置" &&
        DescribeCardChoice(CardId(s, 118), true, 1) == "选1张手牌弃置" &&
        DescribeCardChoice(CardId(s, 118), true, 2).empty(), "早有准备+ 应有两次独立选择");
  Check(DescribeCardChoice(CardId(c, 10), false) == "选至多3张手牌消耗" &&
        DescribeCardChoice(CardId(i, 105), true) == "从弃牌堆选1张牌放到抽牌堆顶",
        "可选上限或候选牌区错误");
}

void CheckStatuses() {
  for (const auto id : {kPoisonStatus, kStrengthStatus, kWeakStatus, kVulnerableStatus,
                        kDexterityStatus, kFrailStatus, kArtifactStatus, kTemporaryStrengthStatus,
                        kFocusStatus, kRendStatus, kTemporaryDexterityStatus}) {
    Check(StatusName(id) != "未知状态" && DescribeStatus(id) != "未知状态" &&
          !DescribeStatus(id).empty(), "状态缺少说明");
  }
  Check(StatusName(kVulnerableStatus) == "易伤" && StatusName(kFrailStatus) == "脆弱" &&
        DescribeStatus(kFocusStatus).find("撕裂") != std::string::npos &&
        StatusName(StatusTypeId{}) == "未知状态", "易伤、脆弱或专注说明错误");
}
}  // namespace

int main() {
  try {
    CheckCatalog();
    CheckCards();
    CheckStatuses();
    std::cout << "[PASS] Card descriptions, choice prompts and status text\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
