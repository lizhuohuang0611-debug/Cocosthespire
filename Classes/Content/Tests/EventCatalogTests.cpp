/***************************************************************************
  文件名称：EventCatalogTests.cpp
  功    能：验证事件目录相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 EventCatalog、Monsters、AncientRelics 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "Content/Events/EventCatalog.h"
#include "Content/Monsters.h"
#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/RelicCatalog.h"

namespace {
using namespace cts::content;
using cts::battle::DeckEntry;
using cts::battle::PlayerId;
using cts::battle::RelicDefinitionId;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于测试中的编号。
 ***************************************************************************/
using Id = EventId;
constexpr auto Ironclad = CardPool::Ironclad;
constexpr DeckEntry strike{CardId(Ironclad, 1)};
constexpr DeckEntry uncommon{CardId(Ironclad, 201)};
constexpr DeckEntry bell{CardId(CardPool::Special, 7)};

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Contains
  功    能：包含。
  输入参数：text：待处理的文本；part：文本参数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 text.find(part) != std::string_view::npos 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool Contains(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

/***************************************************************************
  函数名称：CheckPlayerCopy
  功    能：验证玩家复制的行为。
  输入参数：text：待处理的文本。
  返 回 值：无。
  说    明：处理过程中调用 Require、text.find_first_of。
 ***************************************************************************/
void CheckPlayerCopy(std::string_view text) {
  Require(!text.empty() && text.find_first_of("\r\n") == std::string_view::npos,
          "事件选项须是一段简短的效果说明");
  const auto characters =
      std::count_if(text.begin(), text.end(),
                    [](unsigned char c) { return (c & 0xc0) != 0x80; });
  Require(characters <= 60, "事件选项应保持简短");
  for (std::size_t i = 1; i < text.size(); ++i) {
    Require(!(text[i - 1] >= 'A' && text[i - 1] <= 'Z' && text[i] >= '0' &&
              text[i] <= '9'),
            "事件文案不得显示遗物、卡牌、阵容或招式内部编号");
  }
}

/***************************************************************************
  函数名称：Player
  功    能：计算玩家冒险数据中的玩家。
  输入参数：无。
  返 回 值：玩家冒险数据。
  说    明：处理过程中调用 player.deck.assign、CardId。
 ***************************************************************************/
EventPlayer Player() {
  EventPlayer player;
  player.player = PlayerId{1};
  player.hp = player.maxHp = 80;
  player.gold = 65;
  player.deck.assign(18, strike);
  player.deck.back() = {CardId(Ironclad, 202)};  // 可出售的罕见角色牌
  player.hasCommonRelic = player.hasUncommonRelic = true;
  player.eliteWins = 1;
  return player;
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 EventCatalog、Require、FindEvent。
 ***************************************************************************/
void CheckCatalog() {
  const auto& catalog = EventCatalog();
  Require(catalog.size() == 56 && !FindEvent(Id{}) &&
              !FindEvent(static_cast<Id>(109)),
          "事件总数或空号查询错误");
  std::set<Id> ids;
  std::array<int, 5> counts{};
  int solo = 0, together = 0, vote = 0, individual = 0;
  for (const auto& event : catalog) {
    const int number = static_cast<int>(event.id);
    ++counts.at(number / 100);
    Require(ids.insert(event.id).second && FindEvent(event.id) == &event &&
                !event.name.empty(),
            "事件身份、名称或查询错误");
    const bool three = event.id == Id::T02 || event.id == Id::T03 ||
                       event.id == Id::T04 || event.id == Id::T05 ||
                       event.id == Id::T08 || event.id == Id::T09 ||
                       event.id == Id::T11 || event.id == Id::T21 ||
                       event.id == Id::T24 || event.id == Id::Z05;
    Require(event.options.size() == (three ? 3u : 2u), "事件初选项数量错误");
    for (auto option : event.options) {
      CheckPlayerCopy(option);
      Require(option == "离开。" || Contains(option, "："),
              "选项须展示名称及效果");
    }
    switch (event.decision) {
      case EventDecision::Solo:
        ++solo;
        break;
      case EventDecision::Together:
        ++together;
        break;
      case EventDecision::Vote:
        ++vote;
        break;
      case EventDecision::Individual:
        Require(event.options.back() == "离开。",
                "个人交易的最后一项必须为离开");
        ++individual;
        break;
    }
  }
  Require(counts == std::array<int, 5>{27, 8, 8, 8, 5} && solo == 8 &&
              together == 18 && vote == 26 && individual == 4,
          "分池数量或双人决策规则错误");
  const auto& salvage = FindEvent(Id::Y08)->options;
  Require(Contains(salvage[0], "失去 4 生命，获得 60 金币") &&
              Contains(salvage[1], "失去 12 生命，获得 100 金币") &&
              !Contains(salvage[0], "%") && !Contains(salvage[1], "%"),
          "渗水夹层应展示固定交换");
  const auto& merchant = FindEvent(Id::T21)->options;
  Require(
      Contains(merchant[0], "50 金币") && Contains(merchant[0], "超级铁斩波") &&
          Contains(merchant[1], "25 金币") &&
          Contains(merchant[1], "超级痛击") && Contains(merchant[2], "离开"),
      "卡牌商人价格、牌名或顺序错误");
  Require(Contains(FindEvent(Id::T16)->options[0], "65% 获得 70 金币") &&
              Contains(FindEvent(Id::T16)->options[0], "35% 失去 10 点生命"),
          "随机事件应保留实际风险");
  Require(FindEvent(Id::Y03)->options[0] == "保留整块晶体：获得【盐晶片】。" &&
              Contains(FindEvent(Id::F01)->options[1],
                       "首次攻击前，获得 18 点格挡"),
          "教学遗物和最终事件应显示简单的效果说明");
  Require(Contains(FindEvent(Id::T22)->options[0], "第 3 回合") &&
              Contains(FindEvent(Id::T23)->options[0], "45 金币") &&
              Contains(FindEvent(Id::T23)->options[0], "加赛"),
          "战斗条件奖励预览错误");
}

/***************************************************************************
  函数名称：CheckEncounterPreviews
  功    能：验证遭遇预览的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 FindEventEncounter、Require、Contains。
 ***************************************************************************/
void CheckEncounterPreviews() {
  constexpr std::array eventIds{Id::Y02, Id::Z02, Id::D02};
  constexpr std::array<std::string_view, 3> opponents{
      "锹甲虫和酸囊虫", "石像鬼和守钟人", "网斗士和重装角斗士"};
  constexpr std::array<std::string_view, 3> tags{"W03", "W07", "W11"};
  for (std::size_t i = 0; i < eventIds.size(); ++i) {
    const auto* encounter =
        FindEventEncounter(eventIds[i], static_cast<int>(i) + 1);
    Require(Contains(FindEvent(eventIds[i])->options[0], opponents[i]) &&
                encounter && encounter->tag == tags[i],
            "事件只展示对手名称，同时保持真实阵容不变");
  }
  const auto entry = ArenaOptions(false);
  const auto rematch = ArenaOptions(true);
  for (const auto text : rematch) CheckPlayerCopy(text);
  Require(entry[0] == FindEvent(Id::T23)->options[0] &&
              entry[1] == FindEvent(Id::T23)->options[1] &&
              Contains(entry[0], "登台") && Contains(entry[1], "离开") &&
              Contains(rematch[0], "收手") && Contains(rematch[0], "45 金币") &&
              Contains(rematch[1], "加赛") &&
              Contains(rematch[1], "罕见遗物") && !Contains(entry[0], "矿洞") &&
              !Contains(entry[0], "第 6～9 层"),
          "擂台文案应按阶段简短显示，并与选项下标一致");
  for (int stage = 1; stage <= 3; ++stage) {
    const auto* first = FindEventEncounter(Id::T23, stage);
    const auto* second = FindEventEncounter(Id::T23, stage, true);
    constexpr std::array<std::string_view, 3> firstTags{"W01", "W05", "W09"};
    constexpr std::array<std::string_view, 3> rematchTags{"S01", "S08", "S09"};
    Require(first && second && first->tag == firstTags[stage - 1] &&
                second->tag == rematchTags[stage - 1],
            "简化文案不能改变正式擂台阵容");
  }
  Require(!FindEventEncounter(Id::T23, 0) &&
              !FindEventEncounter(Id::T23, 4, true) &&
              !FindEventEncounter(Id::Y02, 2) &&
              !FindEventEncounter(Id::D02, 3, true),
          "指定战斗不可串图或为非擂台事件追加加赛");
  for (auto id : {Id::T06, Id::T22, Id::Y05, Id::Z06, Id::D05}) {
    Require(Contains(FindEvent(id)->options[0], "普通战斗"),
            "普通战斗不得预告固定对手");
    for (int stage = 1; stage <= 3; ++stage) {
      Require(!FindEventEncounter(id, stage), "普通战斗不可指定阵容");
    }
  }
}

/***************************************************************************
  函数名称：CheckPools
  功    能：验证候选池的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、EventCandidates、Require。
 ***************************************************************************/
void CheckPools() {
  auto poor = Player();
  poor.hp = 1;
  poor.gold = poor.eliteWins = 0;
  poor.deck.clear();
  poor.canGainGold = poor.canGainPotion = poor.hasCommonRelic =
      poor.hasUncommonRelic = false;
  std::set<Id> common;
  for (int n = 1; n <= 27; ++n) common.insert(static_cast<Id>(n));
  auto partner = Player();
  partner.player = PlayerId{2};
  for (int stage = 1; stage <= 3; ++stage) {
    for (int floor : {2, 3, 4, 6, 7, 8, 9}) {
      const auto candidates = EventCandidates(stage, floor, {poor}, {});
      Require(
          candidates.size() == 20 &&
              std::set<Id>(candidates.begin(), candidates.end()).size() == 20,
          "任一常规图应至少有 13 个通用及 7 个本地无门槛候选，不按实装过滤");
      const auto local = EventCandidates(stage, floor, {poor}, common);
      Require(local.size() == 7, "通用全见时应只剩本图 7 个无门槛事件");
      for (int i = 0; i < 7; ++i) {
        Require(static_cast<int>(local[i]) == stage * 100 + i + 1,
                "阶段池串图或条目顺序错误");
      }
      auto seen = common;
      seen.insert(local.begin(), local.end());
      Require(EventCandidates(stage, floor, {poor}, seen).empty(),
              "候选耗尽不得补回已见事件");
      const auto full = EventCandidates(stage, floor, {Player()}, {});
      const auto duo = EventCandidates(stage, floor, {Player(), partner}, {});
      // 测试席位没有可移除的诅咒，T18 不可出现；前半图再排除 T20、T23。
      // 新增遗物摊、收牌人和血契；当前没有可置换遗物。
      Require(full.size() == (floor < 6 ? 31u : 33u) &&
                  duo.size() == (floor < 6 ? 25u : 27u),
              "单人或双人条件池数量错误");
      for (const auto& event : EventCatalog()) {
        const bool present =
            std::find(full.begin(), full.end(), event.id) != full.end();
        Require(present == EligibleEvent(event.id, stage, floor, {Player()}),
                "查询与合池筛选不一致");
        if (event.decision == EventDecision::Solo) {
          Require(std::find(duo.begin(), duo.end(), event.id) == duo.end(),
                  "双人混入单人事件");
        }
      }
    }
    for (int floor : {0, 1, 5, 10, 11, 12}) {
      Require(EventCandidates(stage, floor, {Player()}, {}).empty(),
              "非问号层出现事件");
    }
  }
  Require(
      EventCandidates(4, 1, {poor}, {}) ==
              std::vector<Id>{Id::F01, Id::F02, Id::F03, Id::F04, Id::F05} &&
          EventCandidates(4, 1, {poor, partner}, {Id::F02, Id::T01}) ==
              std::vector<Id>{Id::F01, Id::F03, Id::F04, Id::F05},
      "最终地图池或已见过滤错误");
  Require(EventCandidates(4, 2, {poor}, {}).empty() &&
              EventCandidates(4, 0, {poor}, {}).empty() &&
              EventCandidates(0, 2, {poor}, {}).empty() &&
              EventCandidates(5, 2, {poor}, {}).empty() &&
              EventCandidates(1, 2, {}, {}).empty() &&
              EventCandidates(1, 2, {poor, poor, poor}, {}).empty() &&
              !EligibleEvent(static_cast<Id>(28), 1, 2, {poor}),
          "非法地图、队伍或事件编号未拒绝");
}

/***************************************************************************
  函数名称：CheckTrades
  功    能：验证交易的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Require、EligibleEvent。
 ***************************************************************************/
void CheckTrades() {
  auto p = Player();
  p.gold = 64;
  Require(!EligibleEvent(Id::T24, 1, 2, {p}),
          "金币不足且只能离开时仍抽到遗物摊");
  auto partner = Player();
  partner.player = PlayerId{2};
  Require(EligibleEvent(Id::T24, 1, 2, {p, partner}) &&
              !CanTrade(Id::T24, 0, p, true) &&
              CanTrade(Id::T24, 0, partner, true) &&
              CanTrade(Id::T24, 2, p, true),
          "双人独立资格错误");
  p.hasCommonRelic = false;
  p.gold = 109;
  Require(!EligibleEvent(Id::T24, 1, 2, {p}), "普通池已空时错误跨品质发放");
  p.gold = 110;
  Require(EligibleEvent(Id::T24, 1, 2, {p}) && CanTrade(Id::T24, 1, p, false) &&
              !CanTrade(Id::T24, 3, p, false),
          "罕见报价边界或错误下标");
  p.maxHp = p.hp = 6;
  Require(!EligibleEvent(Id::T26, 1, 2, {p}), "血契不可把生命上限扣至 0");
  p.maxHp = 7;
  Require(EligibleEvent(Id::T26, 1, 2, {p}), "血契应允许只剩 1 点上限");
  p.tradeableRelics.insert(ancient::A02);
  Require(!EligibleEvent(Id::T27, 2, 4, {p}), "不可交出先古遗物");
  p.tradeableRelics.insert(CommonRelic(1));
  Require(EligibleEvent(Id::T27, 2, 4, {p}), "合格普通遗物不能置换");
  p.hasUncommonRelic = false;
  for (auto id : {Id::T24, Id::T26, Id::T27}) {
    Require(!EligibleEvent(id, 2, 4, {p}), "罕见池为空时不可支付代价");
  }
  p.deck = {strike,
            bell,
            {CardId(Ironclad, 106)},
            {CardId(CardPool::Silent, 205)},
            {CardId(CardPool::Colorless, 5)},
            {CardId(CardPool::Event, 11)}};
  Require(!EligibleEvent(Id::T25, 1, 2, {p}),
          "不得出售基础、诅咒、普通、跨角色、无色或事件牌");
  p.deck.push_back({CardId(Ironclad, 202)});
  Require(EligibleEvent(Id::T25, 1, 2, {p}) &&
              EventSalePrice(p, p.deck.back(), false) == 45,
          "本角色罕见牌错误报价");
  p.canGainGold = false;
  Require(!EligibleEvent(Id::T25, 1, 2, {p}), "禁得金币时不可卖牌");
}

/***************************************************************************
  函数名称：CheckSolo
  功    能：验证单人的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Require、EligibleEvent。
 ***************************************************************************/
void CheckSolo() {
  auto p = Player();
  p.gold = 44;
  Require(!EligibleEvent(Id::T13, 1, 2, {p}), "拆线师金币不足");
  p.gold = 45;
  Require(EligibleEvent(Id::T13, 1, 2, {p}), "拆线师应接受恰好 45 金币");
  p.deck = {bell};
  Require(!EligibleEvent(Id::T13, 1, 2, {p}), "不可移除诅咒不满足删牌条件");
  p.gold = 24;
  Require(!EligibleEvent(Id::T21, 1, 2, {p}), "卡牌商人最低价格错误");
  p.gold = 25;
  Require(EligibleEvent(Id::T21, 1, 2, {p}), "卡牌商人无需两项均能购买");
  p.canAddCard = false;
  Require(!EligibleEvent(Id::T21, 1, 2, {p}), "不能永久加牌时排除卡牌商人");

  p = Player();
  p.hp = 12;
  Require(!EligibleEvent(Id::T14, 1, 3, {p}), "旧伤换药生命门槛过低");
  p.hp = 13;
  Require(EligibleEvent(Id::T14, 1, 3, {p}), "旧伤换药生命门槛过高");
  p.canGainPotion = false;
  Require(!EligibleEvent(Id::T14, 1, 3, {p}), "禁得药水时排除旧伤换药");
  p.hp = 14;
  Require(!EligibleEvent(Id::T16, 1, 3, {p}), "绞盘生命门槛过低");
  p.hp = 15;
  Require(EligibleEvent(Id::T16, 1, 3, {p}), "绞盘生命门槛过高");
  p.hp = 16;
  Require(!EligibleEvent(Id::Y08, 1, 3, {p}), "渗水夹层生命门槛过低");
  p.hp = 17;
  Require(EligibleEvent(Id::Y08, 1, 3, {p}), "渗水夹层生命门槛过高");
  p.eliteWins = 0;
  Require(!EligibleEvent(Id::T17, 1, 3, {p}), "无精英胜利时不可领赏");
  p.eliteWins = 1;
  Require(EligibleEvent(Id::T17, 1, 3, {p}), "精英首胜后可以领赏");
  p.canGainGold = false;
  for (auto id : {Id::T16, Id::T17, Id::Y08}) {
    Require(!EligibleEvent(id, 1, 3, {p}), "禁得金币时仍可进入限金币事件");
  }
}

/***************************************************************************
  函数名称：CheckTogether
  功    能：验证一起的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Player、Require、EligibleEvent。
 ***************************************************************************/
void CheckTogether() {
  auto a = Player(), b = Player();
  b.player = PlayerId{2};
  a.hp = 16;
  b.hp = 15;
  Require(!EligibleEvent(Id::T15, 2, 3, {a, b}), "塌方须检查每人生命");
  b.hp = 16;
  b.deck.clear();
  Require(EligibleEvent(Id::T15, 2, 3, {a, b}),
          "不可升级只影响抢救物资，不影响塌方入池");
  a.hp = 17;
  b.hp = 18;
  Require(!EligibleEvent(Id::T20, 2, 6, {a, b}), "马车须检查每人生命");
  a.hp = 18;
  for (auto id : {Id::T20, Id::T23}) {
    for (int floor : {4, 5, 6, 9, 10}) {
      Require(EligibleEvent(id, 2, floor, {a, b}) == (floor >= 6 && floor <= 9),
              "马车或擂台楼层错误");
    }
  }
  b.hasUncommonRelic = false;
  Require(!EligibleEvent(Id::T23, 2, 6, {a, b}),
          "任一人无罕见常规候选时排除擂台");
  b.hasUncommonRelic = true;
  a.canGainGold = false;
  Require(!EligibleEvent(Id::T23, 2, 9, {a, b}) &&
              EligibleEvent(Id::T20, 2, 9, {a, b}),
          "禁得金币只应排除擂台而非马车");
  b.deck.assign(17, strike);
  Require(!EligibleEvent(Id::T19, 3, 4, {a, b}), "行李门槛不是合计牌数");
  b.deck.push_back(strike);
  Require(EligibleEvent(Id::T19, 3, 4, {a, b}), "行李应按实例计数");
  b.deck.assign(18, bell);
  Require(!EligibleEvent(Id::T19, 3, 4, {a, b}) &&
              !EligibleEvent(Id::T18, 3, 4, {b}),
          "铃铛的诅咒不可作为行李或消字墨的删除目标");
}

/***************************************************************************
  函数名称：CheckCards
  功    能：验证卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Require、CanRemoveEventCard。
 ***************************************************************************/
void CheckCards() {
  for (const auto& entry :
       {DeckEntry{}, bell, DeckEntry{CardId(CardPool::Special, 4)},
        DeckEntry{CardId(CardPool::Special, 1)},
        DeckEntry{CardId(CardPool::Ronin, 601)}}) {
    Require(!CanRemoveEventCard(entry) && !CanUpgradeEventCard(entry),
            "未知、衍生、状态或锁定牌不可操作");
  }
  const DeckEntry upgraded{uncommon.definition, true};
  const DeckEntry colorless{CardId(CardPool::Colorless, 1)};
  Require(CanRemoveEventCard(upgraded) && !CanUpgradeEventCard(upgraded) &&
              CanRemoveEventCard(colorless) && CanUpgradeEventCard(colorless) &&
              CanUpgradeEventCard(uncommon),
          "永久牌目标应依据设计目录和当前形态，不依赖战斗实装");
  auto p = Player();
  p.gold = 64;
  Require(!EligibleEvent(Id::Z08, 2, 4, {p}), "维修凭单金币不足");
  p.gold = 65;
  p.canGainPotion = false;
  p.deck = {strike,
            upgraded,
            colorless,
            {CardId(Ironclad, 101)},
            {CardId(CardPool::Silent, 201)}};
  Require(!EligibleEvent(Id::Z08, 2, 4, {p}),
          "维修凭单只应接受本角色可升级的罕见、稀有牌");
  for (auto card : {uncommon, DeckEntry{CardId(Ironclad, 301)}}) {
    p.deck = {card};
    Require(EligibleEvent(Id::Z08, 2, 4, {p}), "禁得药水不阻止凭单升级");
  }
  p.hp = 20;
  p.deck = {strike};
  Require(!EligibleEvent(Id::D08, 3, 4, {p}), "断羽医师生命门槛过低");
  p.hp = 21;
  Require(EligibleEvent(Id::D08, 3, 4, {p}), "基础角色牌可变化");
  p.deck = {upgraded};
  Require(EligibleEvent(Id::D08, 3, 4, {p}), "变化后升级不要求原牌可升级");
  p.deck = {colorless, bell, {CardId(CardPool::Silent, 1)}};
  Require(!EligibleEvent(Id::D08, 3, 4, {p}), "非本角色牌不符合变化门槛");
}

// A 池固定抽 A02；普通宝箱固定抽普通品质。非法池即使抽不到混入项也应整体拒绝。
/***************************************************************************
  类型名称：Rolls
  功    能：组织随机抽取的均匀索引。
  说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct Rolls final : cts::battle::DecisionRandom {
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：覆写基类的 uniformIndex 接口。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    return count == 8 ? 1u : 0u;
  }
};

/***************************************************************************
  函数名称：CheckRelics
  功    能：验证遗物的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、AncientOffer::Draw、DrawC03Chest。
 ***************************************************************************/
void CheckRelics() {
  const std::array<Id, 9> sources{Id::Y01, Id::Y02, Id::Y03, Id::Z01, Id::Z02,
                                  Id::Z03, Id::D01, Id::D02, Id::D03};
  const std::vector<RegularRelicCandidate> regular{
      {RelicDefinitionId{101}, Rarity::Common},
      {RelicDefinitionId{102}, Rarity::Common}};
  Rolls rolls;
  Require(AncientOffer::Draw(Ironclad, false, rolls, regular) &&
              DrawC03Chest(regular, rolls) &&
              !FindEventRelic(RelicDefinitionId{4000}) &&
              !FindEventRelic(RelicDefinitionId{4010}),
          "常规池或事件专属遗物边界错误");
  for (std::size_t i = 0; i < sources.size(); ++i) {
    const auto& relic = EventRelics()[i];
    Require(static_cast<std::uint32_t>(relic.id) == 4001 + i &&
                FindEventRelic(relic.id) == &relic &&
                relic.source == sources[i] && !relic.name.empty() &&
                Contains(FindEvent(relic.source)->options[0], relic.name),
            "ER01～09 编号、名称或来源错误");
    auto mixed = regular;
    mixed.push_back({relic.id, Rarity::Uncommon});
    Require(!AncientOffer::Draw(Ironclad, false, rolls, mixed) &&
                !DrawC03Chest(mixed, rolls),
            "事件专属遗物不得进入 A02 或 C03 常规池");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行事件目录相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckCatalog();
    CheckEncounterPreviews();
    CheckPools();
    CheckTrades();
    CheckSolo();
    CheckTogether();
    CheckCards();
    CheckRelics();
    std::cout << "[PASS] 事件目录、候选筛选、永久牌目标及专属遗物隔离\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
