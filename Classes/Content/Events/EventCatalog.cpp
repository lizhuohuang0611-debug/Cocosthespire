/***************************************************************************
  文件名称：EventCatalog.cpp
  功    能：实现维护事件选项、出现条件和目标限制。
  调用关系：RelicInfo、TutorialScenario、EventRun 引用本文件的实现，
            主要使用 CardRewards、Monsters、RelicPool 中的声明。
  说    明：对应 EventCatalog.h 的接口，文件内辅助逻辑服务于维护事件选项、出现条件和目标限制。
 ***************************************************************************/
#include "Content/Events/EventCatalog.h"

#include <algorithm>
#include <limits>

#include "Content/CardRewards.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
using battle::DeckEntry;
using battle::RelicDefinitionId;

/***************************************************************************
  函数名称：FindEventEncounter
  功    能：查找事件遭遇。
  输入参数：id：事件编号；stage：当前章节；rematch：是否重赛。
  返 回 值：怪物遭遇指针，未找到时返回 nullptr。
  说    明：处理过程中调用 FindMonsterEncounter。
 ***************************************************************************/
const MonsterEncounter* FindEventEncounter(EventId id, int stage,
                                           bool rematch) {
  if (stage < 1 || stage > 3) return nullptr;
  if (id == EventId::T23) {
    // 首场 W01/W05/W09；加赛 S01/S08/S09，第二图是强怪池第 4 组。
    if (rematch)
      return FindMonsterEncounter(
          {EncounterPool::Strong, stage, stage == 2 ? 4 : 1});
    return FindMonsterEncounter({EncounterPool::Weak, stage, 1});
  }
  constexpr std::array<EventId, 3> local{EventId::Y02, EventId::Z02,
                                         EventId::D02};
  if (rematch || id != local[stage - 1]) return nullptr;
  return FindMonsterEncounter({EncounterPool::Weak, stage, 3});  // W03/W07/W11
}

/***************************************************************************
  函数名称：ArenaOptions
  功    能：取得竞技场选项。
  输入参数：rematch：是否重赛。
  返 回 值：array字符串视图2。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
std::array<std::string_view, 2> ArenaOptions(bool rematch) {
  if (rematch)
    return {"收手：每人获得 45 金币。", "加赛：获胜后每人获得 1 件罕见遗物。"};
  return {"登台：获胜后可领 45 金币或选择加赛。", "离开。"};
}

/***************************************************************************
  函数名称：EventCatalog
  功    能：取得事件目录。
  输入参数：无。
  返 回 值：事件信息列表的引用。
  说    明：处理过程中调用 ArenaOptions。
 ***************************************************************************/
const std::vector<EventInfo>& EventCatalog() {
  constexpr auto Solo = EventDecision::Solo;
  constexpr auto Together = EventDecision::Together;
  constexpr auto Vote = EventDecision::Vote;
  constexpr auto Individual = EventDecision::Individual;
  static const auto arena = ArenaOptions(false);
  // 面向玩家的选项只写实际代价与效果，入池条件和规则细节不在这里展开。
  static const std::vector<EventInfo> events{
      {EventId::T01,
       "路旁诊所",
       Vote,
       {"包扎：恢复 14 点生命。", "调养：最大生命和当前生命各 +4。"}},
      {EventId::T02,
       "两只发条盒",
       Vote,
       {"校紧短簧：自选升级 1 张基础牌。", "换上长簧：自选变化 1 张本角色牌。",
        "离开。"}},
      {EventId::T03,
       "被雨打湿的货单",
       Vote,
       {"收现钱：获得 25 金币。", "取货：选 1 张罕见角色牌。", "离开。"}},
      {EventId::T04,
       "药剂学徒",
       Vote,
       {"试制品：获得 1 瓶随机罕见药水。", "常备品：获得 2 瓶随机普通药水。",
        "抄下配方：下场首回合获得 8 点格挡。"}},
      {EventId::T05,
       "磨具摊",
       Vote,
       {"磨刃：升级 1 张攻击牌。", "缝补：升级 1 张技能牌。",
        "拿走边料：下场首回合获得 10 点格挡。"}},
      {EventId::T06,
       "临时护送",
       Together,
       {"接单：普通战斗，获胜后额外获得 20 金币。", "让路：不战斗。"}},
      {EventId::T07,
       "无人看守的书摊",
       Vote,
       {"挑一本：选 1 张罕见无色牌。", "挑两本：选 2 次普通角色牌。"}},
      {EventId::T08,
       "遗落的背囊",
       Vote,
       {"取遗物：获得 1 件随机普通遗物。",
        "取手册：选 1 张已升级的普通角色牌。", "离开。"}},
      {EventId::T09,
       "流动戏班",
       Vote,
       {"上台比试：选 1 张罕见角色攻击牌。",
        "学习身法：选 1 张罕见角色技能牌。", "离开。"}},
      {EventId::T10,
       "装订铺",
       Together,
       {"拆页：选 1 张角色牌进行变化。", "装订：选 1 张已升级的普通角色牌。"}},
      {EventId::T11,
       "长途驿站",
       Vote,
       {"住一夜：恢复 20% 最大生命。",
        "提前出发：下场首次洗牌后额外抽 2 张牌。", "离开。"}},
      {EventId::T12,
       "寄存柜",
       Together,
       {"带走口粮：最大生命和当前生命各 +3。",
        "存到下场：下场获胜后恢复 16 点生命。"}},
      {EventId::T22,
       "焚毁通缉令",
       Together,
       {"追捕：普通战斗，第 3 回合结束前获胜，每人额外升级 1 张牌。",
        "撕下存根：不战斗，下场首回合获得 6 点格挡。"}},

      {EventId::T13,
       "拆线师",
       Solo,
       {"删牌：花 45 金币删除 1 张牌。", "离开。"}},
      {EventId::T14,
       "旧伤换药",
       Solo,
       {"换药：失去 8 点生命，获得 1 瓶随机稀有药水。", "离开。"}},
      {EventId::T15,
       "塌方",
       Together,
       {"清路：每人失去 6 点生命，下场开战获得 1 点力量。",
        "抢救物资：每人失去 10 点生命，升级 1 张牌。"}},
      {EventId::T16,
       "试拉绞盘",
       Solo,
       {"拉动：65% 获得 70 金币，35% 失去 10 点生命。", "离开。"}},
      {EventId::T17,
       "幸存者的收据",
       Solo,
       {"领赏：获得 45 金币。", "换物：选 1 张稀有角色牌。"}},
      {EventId::T18,
       "消字墨",
       Together,
       {"洗去：各自删除 1 张诅咒。", "保留：每人最大生命和当前生命各 +7。"}},
      {EventId::T19,
       "过重的行李",
       Together,
       {"减重：各自删除 1 张牌。", "分类：各自升级最多 2 张普通牌。"}},
      {EventId::T20,
       "抛锚的马车",
       Together,
       {"帮忙推车：每人失去 5 点生命，获得 35 金币。",
        "拆轮修桥：每人失去 3 点生命，下场首回合额外抽 2 张牌。"}},
      {EventId::T21,
       "卡牌商人",
       Solo,
       {"最平衡的卡牌：花 50 金币购买【超级铁斩波】。",
        "最完美的卡牌：花 25 金币购买【超级痛击】。", "离开。"}},
      {EventId::T23, "地下擂台", Together, {arena[0], arena[1]}},

      {EventId::T24,
       "遗物摊",
       Individual,
       {"普通货箱：花 65 金币，获得 1 件随机普通遗物。",
        "罕见货箱：花 110 金币，获得 1 件随机罕见遗物。", "离开。"}},
      {EventId::T25,
       "收牌人",
       Individual,
       {"出售：卖出 1 张角色奖励牌，罕见 45 金币，稀有 80 金币。", "离开。"}},
      {EventId::T26,
       "血契",
       Individual,
       {"签约：失去 6 点最大生命，获得 1 件随机罕见遗物。", "离开。"}},
      {EventId::T27,
       "旧物置换",
       Individual,
       {"置换：用 1 件普通遗物换 1 件随机罕见遗物。", "离开。"}},

      {EventId::Y01,
       "井底的灯",
       Vote,
       {"修好提灯：获得【回照灯】。", "拆卖铜件：获得 55 金币。"}},
      {EventId::Y02,
       "留下的工牌",
       Together,
       {"替人交班：迎战锹甲虫和酸囊虫，获胜后获得【交班牌】。",
        "退回工牌：恢复 6 点生命。"}},
      {EventId::Y03,
       "盐晶分拣台",
       Vote,
       {"保留整块晶体：获得【盐晶片】。", "研成粉：自选升级 1 张牌。"}},
      {EventId::Y04,
       "绳梯",
       Vote,
       {"爬快一点：下场首回合多 1 点能量。",
        "练习绳结：自选升级 1 张技能牌。"}},
      {EventId::Y05,
       "矿车侧翻",
       Together,
       {"清理矿道：普通战斗，获胜后额外升级 1 张普通牌。",
        "绕路：下场首回合获得 5 点格挡。"}},
      {EventId::Y06,
       "风镐零件",
       Vote,
       {"改装刀柄：选 1 张已升级的普通角色攻击牌。",
        "换上护手：选 1 张已升级的普通角色技能牌。"}},
      {EventId::Y07,
       "封井告示",
       Vote,
       {"拿走地图：选 1 张罕见角色牌。",
        "抄下记号：下场首回合从抽牌堆选 1 张技能牌加入手牌。"}},
      {EventId::Y08,
       "渗水夹层",
       Solo,
       {"钻过裂缝：失去 4 生命，获得 60 金币。",
        "冒水打捞：失去 12 生命，获得 100 金币。"}},

      {EventId::Z01,
       "慢一拍的钟",
       Vote,
       {"留下慢针：获得【慢针】。", "立即上弦：下场前 2 回合各多 1 点能量。"}},
      {EventId::Z02,
       "断齿齿轮",
       Together,
       {"挑战守卫：迎战石像鬼和守钟人，获胜后获得【缺齿轮】。",
        "捡零件：获得 25 金币。"}},
      {EventId::Z03,
       "报时员的饭盒",
       Vote,
       {"带走饭盒：获得【铜饭盒】。", "现在吃掉：恢复 18 点生命。"}},
      {EventId::Z04,
       "镜面表盘",
       Together,
       {"照向自己：复制 1 张普通角色牌。", "照向墙面：选 1 张罕见无色牌。"}},
      {EventId::Z05,
       "换班铃",
       Vote,
       {"敲两声：升级最多 2 张普通牌。",
        "敲三声：变化 1 张角色牌，再升级新牌。", "离开。"}},
      {EventId::Z06,
       "暗门后的动静",
       Together,
       {"打开门：普通战斗，获胜后额外获得 1 瓶罕见药水。",
        "卡住门闩：下场开战获得 1 层人工制品。"}},
      {EventId::Z07,
       "遗失的时刻",
       Vote,
       {"追回：下场首回合额外抽 3 张牌。",
        "推迟：下场首次为固定费用牌支付至少 2 点能量后，返还 2 点能量。"}},
      {EventId::Z08,
       "维修凭单",
       Solo,
       {"维修：花 65 金币升级 1 张罕见或稀有角色牌，并获得 1 瓶普通药水。",
        "离开。"}},

      {EventId::D01,
       "折断的羽轴",
       Vote,
       {"装在护腕上：获得【羽轴护腕】。", "作书签：选 1 张稀有无色牌。"}},
      {EventId::D02,
       "空冠决斗",
       Together,
       {"接战：迎战网斗士和重装角斗士，获胜后获得【空冠】。",
        "谢绝：下场首回合获得 8 点格挡。"}},
      {EventId::D03,
       "告解台下",
       Vote,
       {"拿走灰印：获得【灰印】。", "洗去字迹：删除 1 张牌。"}},
      {EventId::D04,
       "受损的壁画",
       Together,
       {"修复：升级 1 张牌。", "记录：选 1 张已升级的罕见角色牌。"}},
      {EventId::D05,
       "破开的侧门",
       Together,
       {"迎战：普通战斗，获胜后额外获得 40 金币。",
        "藏身：下场开战时，所有敌人获得 1 层虚弱。"}},
      {EventId::D06,
       "失光回廊",
       Vote,
       {"随火走：选 1 张稀有角色牌。",
        "循声走：下场首回合的第一张攻击牌重放 1 次。"}},
      {EventId::D07,
       "授勋台",
       Vote,
       {"领战功：获得 60 金币。", "领护符：下场战斗开始时获得 2 层人工制品。"}},
      {EventId::D08,
       "断羽医师",
       Solo,
       {"尝试修复：失去 12 点生命，变化 1 张角色牌，再升级新牌。",
        "接受治疗：恢复 10 点生命。"}},

      {EventId::F01,
       "库门前的秤",
       Vote,
       {"卸下负重：首回合多 2 点能量。",
        "压住秤盘：巨龙首次攻击前，获得 18 点格挡。"}},
      {EventId::F02,
       "铸币模具",
       Vote,
       {"取出硬币：首回合抽牌后，手牌加入 1 张【金币】。",
        "封住浇口：巨龙熔化金币前，移除最多 2 张未消耗的【金币】。"}},
      {EventId::F03,
       "隔热衬衣",
       Vote,
       {"厚衬：巨龙第二阶段首次攻击前，获得 20 点格挡。",
        "薄衬：巨龙发怒后，前 3 次回合结束时在手牌造成伤害前获得 7 点格挡。"}},
      {EventId::F04,
       "刻字刀",
       Together,
       {"刻盾：下一战开始时获得 1 层人工制品。",
        "刻刃：下一战开始时获得 2 点力量。"}},
      {EventId::F05,
       "库房暗格",
       Vote,
       {"拿工具：开战时，手牌加入 1 张临时【净化+】。",
        "拿图纸：开战时，手牌加入 1 张临时【战略大师】。"}},
  };
  return events;
}

/***************************************************************************
  函数名称：FindEvent
  功    能：计算事件信息中的查找事件。
  输入参数：id：事件编号。
  返 回 值：事件信息指针。
  说    明：处理过程中调用 EventCatalog。
 ***************************************************************************/
const EventInfo* FindEvent(EventId id) {
  const auto& events = EventCatalog();
  const auto it = std::find_if(events.begin(), events.end(),
                               [id](const auto& e) { return e.id == id; });
  return it == events.end() ? nullptr : &*it;
}

/***************************************************************************
  函数名称：EventRelics
  功    能：取得事件遗物。
  输入参数：无。
  返 回 值：array事件遗物信息9的引用。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
const std::array<EventRelicInfo, 9>& EventRelics() {
  static constexpr std::array<EventRelicInfo, 9> relics{{
      {RelicDefinitionId{4001}, "回照灯", EventId::Y01},
      {RelicDefinitionId{4002}, "交班牌", EventId::Y02},
      {RelicDefinitionId{4003}, "盐晶片", EventId::Y03},
      {RelicDefinitionId{4004}, "慢针", EventId::Z01},
      {RelicDefinitionId{4005}, "缺齿轮", EventId::Z02},
      {RelicDefinitionId{4006}, "铜饭盒", EventId::Z03},
      {RelicDefinitionId{4007}, "羽轴护腕", EventId::D01},
      {RelicDefinitionId{4008}, "空冠", EventId::D02},
      {RelicDefinitionId{4009}, "灰印", EventId::D03},
  }};
  return relics;
}

/***************************************************************************
  函数名称：FindEventRelic
  功    能：查找事件遗物。
  输入参数：id：遗物定义编号。
  返 回 值：事件遗物信息指针。
  说    明：处理过程中调用 EventRelics。
 ***************************************************************************/
const EventRelicInfo* FindEventRelic(RelicDefinitionId id) {
  const auto& relics = EventRelics();
  const auto it = std::find_if(relics.begin(), relics.end(),
                               [id](const auto& r) { return r.id == id; });
  return it == relics.end() ? nullptr : &*it;
}

/***************************************************************************
  函数名称：EventSalePrice
  功    能：取得事件出售价格。
  输入参数：player：玩家冒险数据；entry：当前记录；duo：是否双人。
  返 回 值：事件出售价格。
  说    明：处理过程中调用 FindCardInfo、card->IsCharacterReward、card->CanPlayForm。
 ***************************************************************************/
int EventSalePrice(const EventPlayer& player, const DeckEntry& entry,
                   bool duo) {
  const auto* card = FindCardInfo(entry.definition);
  if (!player.canGainGold || !card || card->pool != player.character ||
      !card->IsCharacterReward(duo) || !card->CanPlayForm(entry.upgraded) ||
      !CanRemoveEventCard(entry))
    return 0;
  const int value = card->rarity == Rarity::Rare       ? 80
                    : card->rarity == Rarity::Uncommon ? 45
                                                       : 0;
  return player.gold <= std::numeric_limits<int>::max() - value ? value : 0;
}

/***************************************************************************
  函数名称：CanTrade
  功    能：判断能否交易。
  输入参数：id：事件编号；option：选项下标；player：玩家冒险数据；duo：是否双人。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 FindEvent。
 ***************************************************************************/
bool CanTrade(EventId id, std::size_t option, const EventPlayer& player,
              bool duo) {
  const auto* event = FindEvent(id);
  if (!event || event->decision != EventDecision::Individual ||
      option >= event->options.size())
    return false;
  if (option + 1 == event->options.size()) return true;
  switch (id) {
    case EventId::T24:
      return option == 0
                 ? player.hasCommonRelic && player.gold >= kCommonTradePrice
                 : player.hasUncommonRelic &&
                       player.gold >= kUncommonTradePrice;
    case EventId::T25:
      return std::any_of(player.deck.begin(), player.deck.end(),
                         [&](const auto& card) {
                           return EventSalePrice(player, card, duo) > 0;
                         });
    case EventId::T26:
      return player.hasUncommonRelic && player.maxHp > kPactCost;
    case EventId::T27:
      return player.hasUncommonRelic &&
             std::any_of(player.tradeableRelics.begin(),
                         player.tradeableRelics.end(), CanTradeInRelic);
    default:
      return false;
  }
}

namespace {

/***************************************************************************
  函数名称：IsPermanentCard
  功    能：判断是否永久牌。
  输入参数：card：卡牌目录条目。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool IsPermanentCard(const CardInfo& card) {
  if (card.pool == CardPool::Event) return true;
  return card.pool != CardPool::Special && card.rarity != Rarity::Special &&
         card.kind != CardKind::Status && card.kind != CardKind::Curse;
}

/***************************************************************************
  函数名称：MeetsRequirement
  功    能：满足要求。
  输入参数：id：事件编号；player：玩家冒险数据。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于游戏内容中的维护事件选项、出现条件和目标限制。
 ***************************************************************************/
bool MeetsRequirement(EventId id, const EventPlayer& player) {
  const auto& deck = player.deck;
  switch (id) {
    case EventId::T13:
      return player.gold >= 45 &&
             std::any_of(deck.begin(), deck.end(), CanRemoveEventCard);
    case EventId::T14:
      return player.hp >= 13 && player.canGainPotion;
    case EventId::T15:
      return player.hp >= 16;
    case EventId::T16:
      return player.hp >= 15 && player.canGainGold;
    case EventId::T17:
      return player.eliteWins >= 1 && player.canGainGold;
    case EventId::T18:
      return std::any_of(deck.begin(), deck.end(), [](const DeckEntry& entry) {
        const auto* card = FindCardInfo(entry.definition);
        return card && card->kind == CardKind::Curse &&
               CanRemoveEventCard(entry);
      });
    case EventId::T19:
      return deck.size() >= 18 &&
             std::any_of(deck.begin(), deck.end(), CanRemoveEventCard);
    case EventId::T20:
      return player.hp >= 18;
    case EventId::T21:
      return player.gold >= 25 && player.canAddCard && deck.size() < 4096;
    case EventId::T23:
      return player.canGainGold && player.hasUncommonRelic;
    case EventId::Y08:
      return player.hp >= 17 && player.canGainGold;
    case EventId::Z08:
      return player.gold >= 65 &&
             std::any_of(deck.begin(), deck.end(), [&](const DeckEntry& entry) {
               const auto* card = FindCardInfo(entry.definition);
               return card && card->pool == player.character &&
                      card->IsCharacterReward(false) &&
                      (card->rarity == Rarity::Uncommon ||
                       card->rarity == Rarity::Rare) &&
                      CanUpgradeEventCard(entry);
             });
    case EventId::D08:
      return player.hp >= 21 &&
             std::any_of(deck.begin(), deck.end(), [&](const DeckEntry& entry) {
               const auto* card = FindCardInfo(entry.definition);
               return card && card->pool == player.character &&
                      card->pool != CardPool::Colorless &&
                      !card->multiplayerOnly && IsPermanentCard(*card) &&
                      !TransformCandidates(entry.definition, false).empty();
             });
    default:
      return true;
  }
}

/***************************************************************************
  函数名称：Eligible
  功    能：符合条件。
  输入参数：event：当前事件；stage：当前章节；floor：地图楼层；players：参与本局的玩家列表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanTrade。
 ***************************************************************************/
bool Eligible(const EventInfo& event, int stage, int floor,
              const std::vector<EventPlayer>& players) {
  if (players.empty() || players.size() > 2 ||
      (event.decision == EventDecision::Solo && players.size() != 1))
    return false;
  const int pool = static_cast<int>(event.id) / 100;
  if (stage == 4) return floor == 1 && pool == 4;
  // 常规图只有第 2～4、6～9 层可出现问号；第 5 层固定为宝箱。
  if (stage < 1 || stage > 3 || (pool != 0 && pool != stage) || floor < 2 ||
      floor == 5 || floor > 9)
    return false;
  if ((event.id == EventId::T20 || event.id == EventId::T23) && floor < 6)
    return false;
  if (event.decision == EventDecision::Individual) {
    for (const auto& player : players) {
      for (std::size_t i = 0; i + 1 < event.options.size(); ++i) {
        if (CanTrade(event.id, i, player, players.size() == 2)) return true;
      }
    }
    return false;
  }
  return std::all_of(players.begin(), players.end(),
                     [&](const EventPlayer& player) {
                       return MeetsRequirement(event.id, player);
                     });
}

}  // namespace

/***************************************************************************
  函数名称：EligibleEvent
  功    能：符合条件事件。
  输入参数：id：事件编号；stage：当前章节；floor：地图楼层；players：参与本局的玩家列表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FindEvent、Eligible。
 ***************************************************************************/
bool EligibleEvent(EventId id, int stage, int floor,
                   const std::vector<EventPlayer>& players) {
  const auto* event = FindEvent(id);
  return event && Eligible(*event, stage, floor, players);
}

/***************************************************************************
  函数名称：EventCandidates
  功    能：取得事件候选。
  输入参数：stage：当前章节；floor：地图楼层；players：参与本局的玩家列表；seen：已见过的条目。
  返 回 值：事件编号列表。
  说    明：处理过程中调用 EventCatalog、Eligible。
 ***************************************************************************/
std::vector<EventId> EventCandidates(int stage, int floor,
                                     const std::vector<EventPlayer>& players,
                                     const std::set<EventId>& seen) {
  std::vector<EventId> result;
  for (const auto& event : EventCatalog()) {
    if (!seen.count(event.id) && Eligible(event, stage, floor, players))
      result.push_back(event.id);
  }
  return result;
}

/***************************************************************************
  函数名称：CanRemoveEventCard
  功    能：判断能否移除事件牌。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 FindCardInfo、CardId、IsPermanentCard。
 ***************************************************************************/
bool CanRemoveEventCard(const DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card) return false;
  // 当前目录唯一的诅咒是不可移除的铃铛；不把未登记的牌当作可删诅咒。
  if (card->kind == CardKind::Curse)
    return card->id != CardId(CardPool::Special, 7);
  return IsPermanentCard(*card);
}

/***************************************************************************
  函数名称：CanUpgradeEventCard
  功    能：判断能否升级事件牌。
  输入参数：entry：当前记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 FindCardInfo、NextCardUpgrade、IsPermanentCard。
 ***************************************************************************/
bool CanUpgradeEventCard(const DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (card && card->pool == CardPool::Event)
    return NextCardUpgrade(entry).has_value();
  return card && IsPermanentCard(*card) && !entry.upgraded &&
         card->upgradedCost.has_value();
}

}  // namespace cts::content
