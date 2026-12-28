/***************************************************************************
  文件名称：CardDescriptionTests.cpp
  功    能：核对卡牌说明、选择提示和状态文本。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 CardDescriptions、StatusIds 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>

#include "Content/CardDescriptions.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Expect
  功    能：核对指定卡牌形态的说明。
  输入参数：pool：可选条目的候选池；number：池内编号；upgraded：是否使用升级形态；expected：预期结果。
  返 回 值：无。
  说    明：使用卡池和局部编号定位卡牌，再比较实际说明和预期文本。
 ***************************************************************************/
void Expect(CardPool pool, std::uint16_t number, bool upgraded,
            const std::string& expected) {
  const auto id = CardId(pool, number);
  const auto text = DescribeCard(id, upgraded);
  Check(text == expected, "卡牌 " + std::to_string(static_cast<unsigned>(id)) +
                              (upgraded ? "+" : "") + " 说明不符：" + text);
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardCatalog、DescribeCard、card.CanPlayForm。
 ***************************************************************************/
void CheckCatalog() {
  int forms = 0, dynamic = 0, choices = 0;
  for (const auto& card : CardCatalog()) {
    for (bool up : {false, true}) {
      const auto text = DescribeCard(DeckEntry{card.id, up});
      const auto label = std::string(card.name) + (up ? "+：" : "：") + text;
      if (!card.CanPlayForm(up)) {
        Check(text == (card.playable ? "此牌没有升级形态" : "此牌尚未开放") &&
                  DescribeCardChoice(card.id, up).empty(),
              label);
        continue;
      }
      ++forms;
      const auto& form = up ? *card.playable->upgraded : card.playable->base;
      Check(!text.empty() && text == DescribeCard(card.id, up) &&
                text != "保留。" && text != "本牌消耗。" &&
                text != "保留。本牌消耗。",
            label);
      for (const auto* bad : {"层状态", "未知", "效果见", "未开放",
                              "没有升级形态", "选择一张牌", "\n"}) {
        Check(text.find(bad) == std::string::npos, label);
      }
      for (std::size_t j = 1; j < text.size(); ++j) {
        Check(!(text[j - 1] >= 'A' && text[j - 1] <= 'Z' && text[j] >= '0' &&
                text[j] <= '9'),
              "卡面不应显示内部编号：" + label);
      }
      Check((text.find("保留。") != std::string::npos) == form.retain, label);
      Check(
          (text.find("本牌消耗。") != std::string::npos) == form.exhaustOnPlay,
          label);
      Check((text.find("固有。") != std::string::npos) == form.innate, label);
      Check((text.find("不可打出。") != std::string::npos) == form.unplayable,
            label);
      if (form.ethereal) Check(text.find("虚无。") != std::string::npos, label);
      if (form.playCondition == PlayCondition::OwnDrawEmpty) {
        Check(text.find("抽牌堆为空") != std::string::npos, label);
      }
      for (const auto* keyword :
           {"固有。", "保留。", "本牌消耗。", "不可打出。", "虚无。"}) {
        Check(text.find(std::string(keyword) + keyword) == std::string::npos,
              label);
      }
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
          if (status->status == kTemporaryStrengthStatus ||
              status->status == kTemporaryDexterityStatus) {
            Check(text.find("本回合") != std::string::npos, label);
            name = status->status == kTemporaryStrengthStatus ? "力量" : "敏捷";
          }
          Check(text.find(name) != std::string::npos, label);
        }
        const auto* pile = std::get_if<PileOperationSpec>(&p->effect);
        if (pile && pile->operation == PileOperation::SampleDraw) {
          const TargetRule draw{TargetDomain::OwnDraw, 1, 1};
          const auto prompt = DescribeCardChoice(card.id, up, groups++, &draw);
          Check(!prompt.empty() && text.find(prompt) != std::string::npos,
                label);
          ++choices;
        }
        const auto* op = std::get_if<ColorlessOperationSpec>(&p->effect);
        if (op && op->operation == ColorlessOperation::Discover) {
          const TargetRule rule{TargetDomain::GeneratedCards, 1, 1};
          const auto prompt = DescribeCardChoice(card.id, up, groups++, &rule);
          Check(!prompt.empty() && text.find(prompt) != std::string::npos,
                label);
          ++choices;
        }
        if (const auto* request = std::get_if<RequestChoiceSpec>(&p->effect)) {
          const auto prompt = DescribeCardChoice(card.id, up, groups);
          Check(!prompt.empty() && text.find(prompt) != std::string::npos &&
                    DescribeCardChoice(card.id, up, groups, &request->rule) ==
                        prompt,
                label);
          ++groups;
          ++choices;
        }
      }
      Check(DescribeCardChoice(card.id, up, groups).empty(), label);
      if (hasRule) ++dynamic;
    }
  }
  Check(forms == 622 && dynamic > 0 && choices > 0, "缺少实装形态或规则样例");
  std::cout << "[PASS] " << forms << " forms, " << dynamic << " dynamic forms, "
            << choices << " choice steps\n";
}

// TSV 只作交接验收，运行游戏无需读取。兼容 Windows 检出的 CRLF 和导出的 LF。
/***************************************************************************
  函数名称：CheckDescriptionsFile
  功    能：验证说明文件的行为。
  输入参数：exportFile：是否export文件。
  返 回 值：无。
  说    明：处理过程中调用 CardCatalog、card.CanPlayForm、DescribeCard。
 ***************************************************************************/
void CheckDescriptionsFile(bool exportFile) {
  constexpr const char* pools[] = {"",     "战士", "猎手", "浪人",
                                   "无色", "特殊", "事件"};
  std::ostringstream rows;
  rows
      << "\xef\xbb\xbf卡池\t局部编号\t定义ID\t卡名\t是否升级\t正式卡面说明（战斗与局外一致）\n";
  for (const auto& card : CardCatalog()) {
    const auto id = static_cast<std::uint32_t>(card.id);
    for (bool up : {false, true}) {
      if (!card.CanPlayForm(up)) continue;
      rows << pools[static_cast<unsigned>(card.pool)] << '\t' << (id & 0xffffu)
           << '\t' << id << '\t' << card.name << (up ? "+\t是\t" : "\t否\t")
           << DescribeCard(card.id, up) << '\n';
    }
  }
  if (exportFile) {
    std::ofstream output(CTS_CARD_TSV, std::ios::binary);
    output << rows.str();
    output.close();
    Check(!output.fail(), "无法写入卡面交接表");
  }
  std::ifstream input(CTS_CARD_TSV);
  Check(input.is_open(), "找不到卡面交接表");
  std::istringstream expected(rows.str());
  std::string line, actual;
  int number = 0;
  while (std::getline(expected, line)) {
    ++number;
    Check(static_cast<bool>(std::getline(input, actual)), "卡面交接表缺行");
    if (!actual.empty() && actual.back() == '\r') actual.pop_back();
    Check(line == actual, "卡面交接表第 " + std::to_string(number) +
                              " 行不符，请核对后运行 --export-tsv");
  }
  Check(!std::getline(input, actual) && input.eof(),
        "卡面交接表有多余行或读取错误");
}

/***************************************************************************
  函数名称：CheckCards
  功    能：验证卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Expect、FindCardInfo、CardId。
 ***************************************************************************/
void CheckCards() {
  constexpr auto i = CardPool::Ironclad, s = CardPool::Silent,
                 r = CardPool::Ronin;
  constexpr auto c = CardPool::Colorless;
  Expect(i, 3, false, "造成8点伤害。给予目标2层易伤。");
  Expect(i, 105, false, "造成9点伤害。从弃牌堆选1张牌放到抽牌堆顶。");
  Expect(i, 107, true, "造成14点伤害。目标的易伤翻倍。本牌消耗。");
  Expect(i, 111, true, "攻击4次，每次对随机敌人造成3点伤害。");
  Expect(i, 205, false, "造成5点伤害2次。获得3点力量。目标获得1点力量。");
  Expect(
      i, 208, true,
      "造成9点伤害。抽1张牌。抽到攻击牌就再抽1张，直到手牌满或抽到非攻击牌。");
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
  Expect(r, 3, false, "获得2点专注。");
  Expect(r, 4, false, "获得7点格挡。选1张手牌放到抽牌堆顶。");
  Expect(r, 105, false, "造成3点伤害2次。选1张手牌放到抽牌堆顶。");
  Expect(r, 105, true, "造成5点伤害2次。选1张手牌放到抽牌堆顶。");
  Expect(r, 107, false, "若你没有专注，造成11点伤害。");
  Expect(r, 107, true, "若你没有专注，造成15点伤害。");
  Expect(r, 109, false, "造成4点伤害。对所有敌人造成3点伤害。");
  Expect(r, 110, false, "造成6点伤害。目标本回合失去2点力量。");
  Expect(r, 207, false, "造成3点伤害2次。若攻击前目标有撕裂，抽1张牌。");
  Expect(r, 207, true, "造成4点伤害2次。若攻击前目标有撕裂，抽2张牌。");
  Expect(r, 216, true, "移除自身2层脆弱。移除自身2层易伤。获得10点格挡。");
  Expect(r, 306, false, "抽2张牌。本次抽到的牌每有1费，获得1点能量。");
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
    Expect(i, 108, true,
           "造成6点伤害。每张打击类牌使伤害增加3点（含本牌和消耗堆）。");
  }
  if (FindCardInfo(CardId(i, 210))->CanPlayForm(true)) {
    Expect(i, 210, true,
           "造成5点伤害。若你本回合失去过生命，再攻击2次，每次造成5点伤害。");
  }
  if (FindCardInfo(CardId(i, 220))->CanPlayForm(false)) {
    Expect(i, 220, false, "获得8点格挡。若你本回合消耗过牌，再获得8点格挡。");
  }
  if (FindCardInfo(CardId(s, 206))->CanPlayForm(true)) {
    Expect(s, 206, true, "造成11点伤害。本回合你每弃1张牌，此牌伤害增加5点。");
  }
  if (FindCardInfo(CardId(s, 303))->CanPlayForm(false)) {
    Expect(s, 303, false,
           "造成1点伤害。本场战斗中，你每抽1张牌，此牌伤害增加1点。");
  }
  Check(DescribeCard(CardDefinitionId{}) == "未知卡牌",
        "未知 ID 不能借用其他卡牌说明");
  Check(DescribeCardChoice(CardId(s, 118), true, 0) == "选1张手牌弃置" &&
            DescribeCardChoice(CardId(s, 118), true, 1) == "选1张手牌弃置" &&
            DescribeCardChoice(CardId(s, 118), true, 2).empty(),
        "早有准备+ 应有两次独立选择");
  Check(DescribeCardChoice(CardId(c, 10), false) == "选至多3张手牌消耗" &&
            DescribeCardChoice(CardId(i, 105), true) ==
                "从弃牌堆选1张牌放到抽牌堆顶",
        "可选上限或候选牌区错误");
}

/***************************************************************************
  函数名称：CheckCardOperations
  功    能：验证牌操作的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Check、DescribeCard。
 ***************************************************************************/
void CheckCardOperations() {
  constexpr auto i = CardPool::Ironclad, s = CardPool::Silent,
                 r = CardPool::Ronin;
  constexpr auto c = CardPool::Colorless;
  const auto discover = CardId(c, 2);
  Check(
      DescribeCard(discover, false).find("本牌消耗。") != std::string::npos &&
          DescribeCard(discover, true).find("本牌消耗。") == std::string::npos,
      "发现只在普通版消耗");
  Expect(CardPool::Special, 7, true, "此牌没有升级形态");
  Expect(r, 115, true, "选1张手牌放到抽牌堆顶。下回合开始时获得2点能量。");
  Expect(c, 1, false, "目标本回合失去9点力量。本牌消耗。");
  Expect(c, 1, true, "目标本回合失去15点力量。本牌消耗。");
  Expect(c, 3, false, "固有。对所有敌人造成11点伤害。本牌消耗。");
  Expect(c, 8, true, "固有。造成等同于你当前抽牌堆张数的伤害。");
  Expect(c, 14, false, "从抽牌堆选1张技能牌加入手牌。本牌消耗。");
  Expect(c, 15, true, "从抽牌堆选1张攻击牌加入手牌。");
  Expect(i, 101, false, "造成6点伤害。复制本牌，放入弃牌堆。");
  Expect(i, 104, true, "造成24点伤害。随机消耗1张手牌。");
  Expect(i, 120, false, "获得7点格挡。随机消耗1张手牌。");
  Expect(i, 120, true, "获得9点格挡。选1张手牌消耗。");
  Expect(i, 226, false, "消耗手中的所有非攻击牌。每消耗1张牌，获得5点格挡。");
  Expect(i, 303, true,
         "消耗所有手牌。每消耗1张牌，对目标造成10点伤害。本牌消耗。");
  Expect(i, 315, false, "将手中的所有攻击牌原位变为【巨石】。");
  Expect(i, 315, true, "将手中的所有攻击牌原位变为【巨石+】。");
  Expect(i, 316, true,
         "消耗所有手牌。每消耗1张牌，将1张随机升级版战士奖励牌加入手牌。");
  Expect(i, 401, true,
         "造成13点伤害。所有存活玩家各生成1张【群情激愤+】，放入弃牌堆。");
  Expect(s, 112, true, "将4张【小刀】加入手牌。本牌消耗。");
  Expect(s, 201, false, "固有。造成11点伤害。本牌消耗。");
  Expect(s, 216, true, "保留。弃置所有手牌。每弃置1张牌，抽1张牌。本牌消耗。");
  Expect(s, 222, true, "分2次，每次选1张手牌弃置。将2张【小刀+】加入手牌。");
  Expect(s, 301, true, "固有。造成13点伤害。给予目标2层易伤。本牌消耗。");
  Expect(s, 302, false, "抽牌堆为空时才能打出。对所有敌人造成60点伤害。");
  Expect(s, 302, true, "抽牌堆为空时才能打出。对所有敌人造成75点伤害。");
  Expect(s, 316, true, "弃置所有手牌。每弃置1张牌，将1张【小刀+】加入手牌。");
  Expect(s, 401, false, "所有存活玩家各将2张【小刀】加入手牌。");
  Expect(
      r, 113, true,
      "保留。选1张手牌放到抽牌堆顶。放回攻击牌，所有敌人本回合失去4点力量；放回其他牌，获得1点能量。");
  Expect(r, 119, false, "选至多2张手牌弃置。每弃置1张牌，获得5点格挡。");
  Expect(r, 120, true, "获得6点格挡。复制本牌，放入弃牌堆。");
  Expect(r, 203, true, "造成8点伤害。此牌在手牌最左侧时，基础伤害为3倍。");
  Expect(r, 218, false, "固有。给予目标2层虚弱。本牌消耗。");
  Expect(r, 218, true, "固有。给予目标3层虚弱。本牌消耗。");

  Check(DescribeCardChoice(CardId(i, 120), false).empty() &&
            DescribeCardChoice(CardId(i, 120), true) == "选1张手牌消耗" &&
            DescribeCardChoice(CardId(i, 315), true).empty(),
        "自动处理不能误报交互选择");
  Check(DescribeCardChoice(CardId(i, 114), false) ==
                "选1张手牌在本场战斗中升级" &&
            DescribeCardChoice(CardId(i, 114), true).empty(),
        "仅选择升级不应误写为弃置");
  Check(DescribeCardChoice(CardId(s, 222), true, 0) == "选1张手牌弃置" &&
            DescribeCardChoice(CardId(s, 222), true, 1) == "选1张手牌弃置" &&
            DescribeCardChoice(CardId(s, 222), true, 2).empty(),
        "隐秘匕首应先完成两次选牌");
  const TargetRule draw{TargetDomain::OwnDraw, 1, 1};
  const TargetRule hand{TargetDomain::OwnHand, 0, 1};
  Check(DescribeCardChoice(CardId(c, 14), false, 0, &draw) ==
                "从抽牌堆选1张技能牌加入手牌" &&
            DescribeCardChoice(CardId(c, 15), true, 0, &draw) ==
                "从抽牌堆选1张攻击牌加入手牌" &&
            DescribeCardChoice(CardId(r, 119), true, 0, &hand) ==
                "选至多1张手牌弃置",
        "应保留检索类型并使用房主实际数量上限");
  Check(DescribeCardChoice(CardId(s, 222), true, 0, &draw).empty() &&
            DescribeCardChoice(CardId(c, 50), false).empty() &&
            DescribeCardChoice(draw) == "从抽牌堆选1张牌" &&
            DescribeCardChoice(TargetRule{TargetDomain::OwnExhaust, 1, 3}) ==
                "从消耗堆选1～3张牌" &&
            DescribeCardChoice(TargetRule{TargetDomain::OwnDiscard, 0, 2}) ==
                "从弃牌堆选至多2张牌",
        "无可靠出牌上下文的选择只提示真实牌区与数量");
}

/***************************************************************************
  函数名称：CheckStatuses
  功    能：验证状态的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、StatusName、DescribeStatus。
 ***************************************************************************/
void CheckStatuses() {
  for (const auto id : {kPoisonStatus, kStrengthStatus, kWeakStatus,
                        kVulnerableStatus, kDexterityStatus, kFrailStatus,
                        kArtifactStatus, kTemporaryStrengthStatus, kFocusStatus,
                        kRendStatus, kTemporaryDexterityStatus, kPlatingStatus,
                        kPetrifyStatus, kFanStatus, kRandomAimStatus}) {
    Check(StatusName(id) != "未知状态" && DescribeStatus(id) != "未知状态" &&
              !DescribeStatus(id).empty(),
          "状态缺少说明");
  }
  Check(StatusName(kVulnerableStatus) == "易伤" &&
            StatusName(kFrailStatus) == "脆弱" &&
            DescribeStatus(kFocusStatus).find("增加1点") != std::string::npos &&
            DescribeStatus(kFocusStatus).find("撕裂则改为增加2点") !=
                std::string::npos &&
            DescribeStatus(kFocusStatus).find("失去生命时清空") !=
                std::string::npos &&
            DescribeStatus(kRendStatus).find("目标行动结束时减少1层") !=
                std::string::npos &&
            StatusName(StatusTypeId{}) == "未知状态",
        "易伤、脆弱、专注或撕裂说明错误");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：检查卡牌、选择提示和状态说明。
  输入参数：argc：命令行参数个数；argv：命令行参数列表。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：可通过 --export-tsv 导出目录，默认对照已有说明文件。
 ***************************************************************************/
int main(int argc, char** argv) {
  try {
    Check(argc == 1 || (argc == 2 && std::string(argv[1]) == "--export-tsv"),
          "用法：cts_card_description_tests [--export-tsv]");
    CheckCatalog();
    CheckCards();
    CheckCardOperations();
    CheckStatuses();
    CheckDescriptionsFile(argc == 2);
    std::cout << "[PASS] Card descriptions, choice prompts and status text\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
