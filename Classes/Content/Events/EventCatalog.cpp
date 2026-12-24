#include "Content/Events/EventCatalog.h"

#include <algorithm>
#include <limits>
#include <string>

#include "Content/CardRewards.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicPool.h"

namespace cts::content {
using battle::DeckEntry;
using battle::RelicDefinitionId;

const MonsterEncounter* FindEventEncounter(EventId id, int stage, bool rematch) {
  if (stage < 1 || stage > 3) return nullptr;
  if (id == EventId::T23) {
    // 首场 W01/W05/W09；加赛 S01/S08/S09，第二图是强怪池第 4 组。
    if (rematch) return FindMonsterEncounter({EncounterPool::Strong, stage, stage == 2 ? 4 : 1});
    return FindMonsterEncounter({EncounterPool::Weak, stage, 1});
  }
  constexpr std::array<EventId, 3> local{EventId::Y02, EventId::Z02, EventId::D02};
  if (rematch || id != local[stage - 1]) return nullptr;
  return FindMonsterEncounter({EncounterPool::Weak, stage, 3});  // W03/W07/W11
}

namespace {
std::string Opponent(EventId id, int stage, bool rematch = false) {
  const auto* encounter = FindEventEncounter(id, stage, rematch);
  if (!encounter || encounter->lineup.empty()) return "阵容缺失";
  return std::string(encounter->tag) + " " + std::string(encounter->name);
}

std::string ArenaMatchup(int stage) {
  return Opponent(EventId::T23, stage) + " → " + Opponent(EventId::T23, stage, true);
}
}  // namespace

const std::vector<EventInfo>& EventCatalog() {
  constexpr auto Solo = EventDecision::Solo;
  constexpr auto Together = EventDecision::Together;
  constexpr auto Vote = EventDecision::Vote;
  constexpr auto Individual = EventDecision::Individual;
  // 选项为 string_view，拼接的文案须与目录同寿命。
  static const std::string arena =
      "登台：指定战斗，无普通战利品（第 6～9 层，每人能获得金币且罕见常规遗物池有余量）。"
      "首胜后可每人拿 45 金币收手，或放弃奖金加赛，连胜每人获得 1 件随机罕见常规遗物。"
      "对阵（首场 → 加赛）：矿洞 " + ArenaMatchup(1) + "；地下古城 " + ArenaMatchup(2) +
      "；王城与神殿 " + ArenaMatchup(3) + "。";
  static const std::string shift = "替人交班：指定战斗 " + Opponent(EventId::Y02, 1) +
      "，胜利获得 ER02 交班牌，每场首次打出基础【打击】后，下次基础【防御】额外获得 6 格挡。";
  static const std::string guard = "挑战守卫：指定战斗 " + Opponent(EventId::Z02, 2) +
      "，胜利获得 ER05 缺齿轮，每回合首次用攻击牌造成恰好 2 段攻击后获得 5 格挡。";
  static const std::string duel = "接战：指定战斗 " + Opponent(EventId::D02, 3) +
      "，胜利获得 ER08 空冠，每场首次用攻击牌造成至少 15 点单段生命伤害后抽 2 张牌。";
  // 按设计表顺序展示；T22 属于无门槛组。选项下标对应首次选择，不展开后续决策。
  static const std::vector<EventInfo> events{
      {EventId::T01, "路旁诊所", Vote,
       {"包扎：恢复 14 生命。", "调养：最大生命和当前生命各加 4。"}},
      {EventId::T02, "两只发条盒", Vote,
       {"校紧短簧：自选升级 1 张基础牌。", "换上长簧：自选变化 1 张本角色牌。", "离开。"}},
      {EventId::T03, "被雨打湿的货单", Vote,
       {"收现钱：获得 25 金币。", "取货：罕见角色牌选牌 1 次。", "离开。"}},
      {EventId::T04, "药剂学徒", Vote,
       {"试制品：获得 1 瓶随机罕见药水。", "常备品：获得 2 瓶随机普通药水。",
        "抄下配方：下场第 1 回合获得 8 格挡。"}},
      {EventId::T05, "磨具摊", Vote,
       {"磨刃：自选升级 1 张攻击牌。", "缝补：自选升级 1 张技能牌。",
        "拿走边料：下场首回合获得 10 格挡。"}},
      {EventId::T06, "临时护送", Together,
       {"接单：普通战斗，胜利后除正常战利品外再得 20 金币。", "让路：不战斗、不领奖。"}},
      {EventId::T07, "无人看守的书摊", Vote,
       {"挑一本：罕见无色牌选牌 1 次。", "挑两本：普通角色牌选牌 2 次。"}},
      {EventId::T08, "遗落的背囊", Vote,
       {"取遗物：获得 1 件随机普通常规遗物。", "取手册：升级版普通角色牌三选一。", "离开。"}},
      {EventId::T09, "流动戏班", Vote,
       {"上台比试：罕见角色攻击牌三选一。", "学习身法：罕见角色技能牌三选一。", "离开。"}},
      {EventId::T10, "装订铺", Together,
       {"拆页：自选变化 1 张可变化的角色牌。", "装订：获得 1 次升级版普通角色牌选牌。"}},
      {EventId::T11, "长途驿站", Vote,
       {"住一夜：恢复最大生命的 20%，向下取整。", "提前出发：下场第一次实际洗牌后抽 2 张牌。",
        "离开。"}},
      {EventId::T12, "寄存柜", Together,
       {"带走口粮：最大生命和当前生命各加 3。", "存到下场：下一场战斗胜利后恢复 16 生命。"}},
      {EventId::T22, "焚毁通缉令", Together,
       {"追捕：普通战斗，胜利获得正常战利品；第 3 回合结束前获胜，每人可额外自选升级 1 张牌（含刚领取的牌）。",
        "撕下存根：避战，下场战斗首回合获得 6 格挡。"}},

      {EventId::T13, "拆线师", Solo,
       {"支付 45 金币：自选删 1 张可删除牌，不增加商店删牌次数。", "离开。"}},
      {EventId::T14, "旧伤换药", Solo,
       {"失去 8 生命：获得 1 瓶随机稀有药水（需生命 ≥13，能获得药水）。", "离开。"}},
      {EventId::T15, "塌方", Together,
       {"清路：每人失去 6 生命，下场开战获得 1 力量（入池需每人生命 ≥16）。",
        "抢救物资：每人失去 10 生命，自选升级 1 张可升级牌。"}},
      {EventId::T16, "试拉绞盘", Solo,
       {"拉动：65% 获得 70 金币，35% 失去 10 生命（需生命 ≥15，能获得金币）。", "离开。"}},
      {EventId::T17, "幸存者的收据", Solo,
       {"领赏：获得 45 金币（需至少 1 场精英胜利，能获得金币）。", "换物：稀有角色牌选牌 1 次。"}},
      {EventId::T18, "消字墨", Together,
       {"洗去：各自删除 1 张可删除诅咒。", "保留：每人最大生命和当前生命各加 7。"}},
      {EventId::T19, "过重的行李", Together,
       {"减重：各自删 1 张可删除牌（入池需每人永久牌组至少 18 张）。",
        "分类：各自从永久牌组中选择至多 2 张普通牌升级。"}},
      {EventId::T20, "抛锚的马车", Together,
       {"帮忙推车：每人失去 5 生命，获得 35 金币（第 6～9 层，入池需每人生命 ≥18）。",
        "拆轮修桥：每人失去 3 生命，下场首回合额外抽 2 张。"}},
      {EventId::T21, "卡牌商人", Solo,
       {"最平衡的卡牌：50 金币购买 1 张超级铁斩波（1 费，获得 7 格挡，造成 7 伤害，可升级两次）。购买后加入永久牌组并结束事件。",
        "最完美的卡牌：25 金币购买 1 张超级痛击（2 费，造成 10 伤害，施加 2 层易伤，可升级两次）。购买后加入永久牌组并结束事件。",
        "离开。"}},
      {EventId::T23, "地下擂台", Together, {arena, "离开：不战斗、不领奖。"}},

      {EventId::T24, "遗物摊", Individual,
       {"普通货箱：支付 65 金币，获得 1 件随机普通常规遗物。",
        "罕见货箱：支付 110 金币，获得 1 件随机罕见常规遗物。", "离开。"}},
      {EventId::T25, "收牌人", Individual,
       {"出售：交出 1 张可删除的本角色奖励牌，罕见得 45 金币，稀有得 80 金币。", "离开。"}},
      {EventId::T26, "血契", Individual,
       {"签约：失去 6 点最大生命，获得 1 件随机罕见常规遗物。当前生命不超过新上限。", "离开。"}},
      {EventId::T27, "旧物置换", Individual,
       {"置换：交出 1 件可置换的普通常规遗物，获得 1 件随机罕见常规遗物。", "离开。"}},

      {EventId::Y01, "井底的灯", Vote,
       {"修好提灯：获得 ER01 回照灯，每场首次将弃牌堆洗回抽牌堆后，可选 1 张洗回的牌加入手牌。",
        "拆卖铜件：获得 55 金币。"}},
      {EventId::Y02, "留下的工牌", Together, {shift, "退回工牌：恢复 6 生命。"}},
      {EventId::Y03, "盐晶分拣台", Vote,
       {"保留整块晶体：获得 ER03 盐晶片，每场首次完全格挡一段正数攻击伤害时，下一张攻击牌首段额外造成 8 伤害。",
        "研成粉：自选升级 1 张牌。"}},
      {EventId::Y04, "绳梯", Vote,
       {"爬快一点：下场首回合获得 1 点额外能量。", "练习绳结：自选升级 1 张技能牌。"}},
      {EventId::Y05, "矿车侧翻", Together,
       {"清理矿道：普通战斗，胜利后额外自选升级 1 张普通牌。", "绕路：下场第 1 回合获得 5 格挡。"}},
      {EventId::Y06, "风镐零件", Vote,
       {"改装刀柄：获得 1 次只含攻击牌的普通角色牌选牌，所选牌升级。",
        "换上护手：获得 1 次只含技能牌的普通角色牌选牌，所选牌升级。"}},
      {EventId::Y07, "封井告示", Vote,
       {"拿走地图：获得 1 次罕见角色牌选牌。", "抄下记号：下场首回合抽牌结束后，从抽牌堆检索 1 张技能牌加入手牌。"}},
      {EventId::Y08, "渗水夹层", Solo,
       {"钻过裂缝：失去 4 生命，获得 60 金币（入池需生命 ≥17，能获得金币）。",
        "冒水打捞：失去 12 生命，获得 100 金币。"}},

      {EventId::Z01, "慢一拍的钟", Vote,
       {"留下慢针：获得 ER04 慢针，每场第 2 回合可保留 1 张手牌，若仍在手中，第 3 回合减 2 费，最低 0，X 费和不可打出牌除外。",
        "立即上弦：下场前 2 个回合各多 1 点能量。"}},
      {EventId::Z02, "断齿齿轮", Together, {guard, "捡零件：获得 25 金币。"}},
      {EventId::Z03, "报时员的饭盒", Vote,
       {"带走饭盒：获得 ER06 铜饭盒，每张常规地图第一次到达火堆时恢复 10 生命，不要求休息。",
        "现在吃掉：恢复 18 生命。"}},
      {EventId::Z04, "镜面表盘", Together,
       {"照向自己：自选 1 张普通角色牌，向永久牌组加入同形态副本。", "照向墙面：罕见无色牌选牌 1 次。"}},
      {EventId::Z05, "换班铃", Vote,
       {"敲两声：自选升级至多 2 张普通牌。", "敲三声：变化 1 张本角色牌，并升级结果。", "离开。"}},
      {EventId::Z06, "暗门后的动静", Together,
       {"打开门：普通战斗，胜利后额外获得 1 瓶罕见药水。", "卡住门闩：下场开战获得 1 层人工制品。"}},
      {EventId::Z07, "遗失的时刻", Vote,
       {"追回：下场首回合额外抽 3 张。", "推迟：下场首次打出 2 费及以上的固定费用牌后，返还 2 点能量（须实付至少 2 点）。"}},
      {EventId::Z08, "维修凭单", Solo,
       {"支付 65 金币：自选升级 1 张可升级的罕见或稀有角色牌，再获得 1 瓶普通药水。", "离开。"}},

      {EventId::D01, "折断的羽轴", Vote,
       {"装在护腕上：获得 ER07 羽轴护腕，每场首次实际支付能量使剩余能量从正数降为 0 时获得 10 格挡。",
        "作书签：稀有无色牌选牌 1 次。"}},
      {EventId::D02, "空冠决斗", Together, {duel, "谢绝：下场首回合获得 8 格挡。"}},
      {EventId::D03, "告解台下", Vote,
       {"拿走灰印：获得 ER09 灰印，每个玩家回合第一次主动消耗一张状态牌后获得 6 格挡。",
        "洗去字迹：自选删 1 张可删除牌。"}},
      {EventId::D04, "受损的壁画", Together,
       {"修复：自选升级 1 张牌。", "记录：获得 1 次罕见角色牌选牌，所选牌为升级版。"}},
      {EventId::D05, "破开的侧门", Together,
       {"迎战：普通战斗，胜利后额外获得 40 金币。", "藏身：下场开战对所有敌人施加 1 层虚弱。"}},
      {EventId::D06, "失光回廊", Vote,
       {"随火走：稀有角色牌三选一。", "循声走：下场首回合第一次实际打出的攻击牌额外重放 1 次。"}},
      {EventId::D07, "授勋台", Vote,
       {"领战功：获得 60 金币。", "领护符：下场战斗开始时获得 2 层人工制品。"}},
      {EventId::D08, "断羽医师", Solo,
       {"尝试修复：失去 12 生命，选择 1 张可变化的角色牌变化并升级结果（需生命 ≥21）。", "接受治疗：恢复 10 生命。"}},

      {EventId::F01, "库门前的秤", Vote,
       {"卸下负重：第 1 回合多 2 能量。", "压住秤盘：首次执行 G2 前获得 18 格挡；若未执行 G2 就转阶段，则改在首次 W2 攻击前获得。"}},
      {EventId::F02, "铸币模具", Vote,
       {"取出硬币：首回合正常抽牌后获得 1 张【金币】，不算抽牌。",
        "封住浇口：W1 执行转化时，先移出至多 2 张未消耗的【金币】，不触发消耗奖励。"}},
      {EventId::F03, "隔热衬衣", Vote,
       {"厚衬：第二阶段首次攻击（W2）前获得 20 格挡。", "薄衬：进入愤怒后前 3 个玩家回合结束时，手牌伤害前各获得 7 格挡。"}},
      {EventId::F04, "刻字刀", Together,
       {"刻盾：下一战开始时获得 1 层人工制品。", "刻刃：下一战开始时获得 2 点力量。"}},
      {EventId::F05, "库房暗格", Vote,
       {"拿工具：开战时将 1 张临时【净化+】加入手牌，不算抽牌。",
        "拿图纸：开战时将 1 张临时【战略大师】加入手牌，不算抽牌。"}},
  };
  return events;
}

const EventInfo* FindEvent(EventId id) {
  const auto& events = EventCatalog();
  const auto it = std::find_if(events.begin(), events.end(), [id](const auto& e) { return e.id == id; });
  return it == events.end() ? nullptr : &*it;
}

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

const EventRelicInfo* FindEventRelic(RelicDefinitionId id) {
  const auto& relics = EventRelics();
  const auto it = std::find_if(relics.begin(), relics.end(), [id](const auto& r) { return r.id == id; });
  return it == relics.end() ? nullptr : &*it;
}

int EventSalePrice(const EventPlayer& player, const DeckEntry& entry, bool duo) {
  const auto* card = FindCardInfo(entry.definition);
  if (!player.canGainGold || !card || card->pool != player.character || !card->IsCharacterReward(duo) ||
      !card->CanPlayForm(entry.upgraded) || !CanRemoveEventCard(entry)) return 0;
  const int value = card->rarity == Rarity::Rare ? 80 : card->rarity == Rarity::Uncommon ? 45 : 0;
  return player.gold <= std::numeric_limits<int>::max() - value ? value : 0;
}

bool CanTrade(EventId id, std::size_t option, const EventPlayer& player, bool duo) {
  const auto* event = FindEvent(id);
  if (!event || event->decision != EventDecision::Individual || option >= event->options.size()) return false;
  if (option + 1 == event->options.size()) return true;
  switch (id) {
    case EventId::T24:
      return option == 0 ? player.hasCommonRelic && player.gold >= kCommonTradePrice
                         : player.hasUncommonRelic && player.gold >= kUncommonTradePrice;
    case EventId::T25:
      return std::any_of(player.deck.begin(), player.deck.end(), [&](const auto& card) {
        return EventSalePrice(player, card, duo) > 0;
      });
    case EventId::T26: return player.hasUncommonRelic && player.maxHp > kPactCost;
    case EventId::T27:
      return player.hasUncommonRelic && std::any_of(player.tradeableRelics.begin(),
                                                    player.tradeableRelics.end(), CanTradeInRelic);
    default: return false;
  }
}

namespace {

bool IsPermanentCard(const CardInfo& card) {
  if (card.pool == CardPool::Event) return true;
  return card.pool != CardPool::Special && card.rarity != Rarity::Special &&
         card.kind != CardKind::Status && card.kind != CardKind::Curse;
}

bool MeetsRequirement(EventId id, const EventPlayer& player) {
  const auto& deck = player.deck;
  switch (id) {
    case EventId::T13:
      return player.gold >= 45 && std::any_of(deck.begin(), deck.end(), CanRemoveEventCard);
    case EventId::T14: return player.hp >= 13 && player.canGainPotion;
    case EventId::T15: return player.hp >= 16;
    case EventId::T16: return player.hp >= 15 && player.canGainGold;
    case EventId::T17: return player.eliteWins >= 1 && player.canGainGold;
    case EventId::T18:
      return std::any_of(deck.begin(), deck.end(), [](const DeckEntry& entry) {
        const auto* card = FindCardInfo(entry.definition);
        return card && card->kind == CardKind::Curse && CanRemoveEventCard(entry);
      });
    case EventId::T19:
      return deck.size() >= 18 && std::any_of(deck.begin(), deck.end(), CanRemoveEventCard);
    case EventId::T20: return player.hp >= 18;
    case EventId::T21: return player.gold >= 25 && player.canAddCard && deck.size() < 4096;
    case EventId::T23: return player.canGainGold && player.hasUncommonRelic;
    case EventId::Y08: return player.hp >= 17 && player.canGainGold;
    case EventId::Z08:
      return player.gold >= 65 && std::any_of(deck.begin(), deck.end(), [&](const DeckEntry& entry) {
        const auto* card = FindCardInfo(entry.definition);
        return card && card->pool == player.character && card->IsCharacterReward(false) &&
               (card->rarity == Rarity::Uncommon || card->rarity == Rarity::Rare) &&
               CanUpgradeEventCard(entry);
      });
    case EventId::D08:
      return player.hp >= 21 && std::any_of(deck.begin(), deck.end(), [&](const DeckEntry& entry) {
        const auto* card = FindCardInfo(entry.definition);
        return card && card->pool == player.character && card->pool != CardPool::Colorless &&
               !card->multiplayerOnly && IsPermanentCard(*card) &&
               !TransformCandidates(entry.definition, false).empty();
      });
    default: return true;
  }
}

bool Eligible(const EventInfo& event, int stage, int floor, const std::vector<EventPlayer>& players) {
  if (players.empty() || players.size() > 2 ||
      (event.decision == EventDecision::Solo && players.size() != 1)) return false;
  const int pool = static_cast<int>(event.id) / 100;
  if (stage == 4) return floor == 1 && pool == 4;
  // 常规图只有第 2～4、6～9 层可出现问号；第 5 层固定为宝箱。
  if (stage < 1 || stage > 3 || (pool != 0 && pool != stage) ||
      floor < 2 || floor == 5 || floor > 9) return false;
  if ((event.id == EventId::T20 || event.id == EventId::T23) && floor < 6) return false;
  if (event.decision == EventDecision::Individual) {
    for (const auto& player : players) {
      for (std::size_t i = 0; i + 1 < event.options.size(); ++i) {
        if (CanTrade(event.id, i, player, players.size() == 2)) return true;
      }
    }
    return false;
  }
  return std::all_of(players.begin(), players.end(), [&](const EventPlayer& player) {
    return MeetsRequirement(event.id, player);
  });
}

}  // namespace

bool EligibleEvent(EventId id, int stage, int floor, const std::vector<EventPlayer>& players) {
  const auto* event = FindEvent(id);
  return event && Eligible(*event, stage, floor, players);
}

std::vector<EventId> EventCandidates(int stage, int floor, const std::vector<EventPlayer>& players,
                                     const std::set<EventId>& seen) {
  std::vector<EventId> result;
  for (const auto& event : EventCatalog()) {
    if (!seen.count(event.id) && Eligible(event, stage, floor, players)) result.push_back(event.id);
  }
  return result;
}

bool CanRemoveEventCard(const DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card) return false;
  // 当前目录唯一的诅咒是不可移除的铃铛；不把未登记的牌当作可删诅咒。
  if (card->kind == CardKind::Curse) return card->id != CardId(CardPool::Special, 7);
  return IsPermanentCard(*card);
}

bool CanUpgradeEventCard(const DeckEntry& entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (card && card->pool == CardPool::Event) return NextCardUpgrade(entry).has_value();
  return card && IsPermanentCard(*card) && !entry.upgraded && card->upgradedCost.has_value();
}

}  // namespace cts::content
