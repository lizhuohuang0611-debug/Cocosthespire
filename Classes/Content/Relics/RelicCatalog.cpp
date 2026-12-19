#include "Content/Relics/RelicCatalog.h"

namespace cts::content {
namespace {
using battle::RelicDefinitionId;

constexpr RelicInfo Common(unsigned n, std::string_view code, std::string_view name,
                           std::string_view effect) {
  return {CommonRelic(n), code, name, RelicSource::Regular, Rarity::Common, std::nullopt, effect};
}

constexpr RelicInfo Uncommon(unsigned n, std::string_view code, std::string_view name,
                             std::string_view effect) {
  return {UncommonRelic(n), code, name, RelicSource::Regular, Rarity::Uncommon, std::nullopt, effect};
}

constexpr RelicInfo Rare(unsigned n, std::string_view code, std::string_view name,
                         std::string_view effect) {
  return {RareRelic(n), code, name, RelicSource::Regular, Rarity::Rare, std::nullopt, effect};
}

constexpr RelicInfo Shop(unsigned n, std::string_view code, std::string_view name,
                         std::string_view effect) {
  return {ShopRelic(n), code, name, RelicSource::Shop, Rarity::Special, std::nullopt, effect};
}

}  // namespace

const std::array<RelicInfo, 132>& RelicCatalog() {
  static constexpr std::array<RelicInfo, 132> catalog = {{
      Common(1, "R-C01", "锚", "首回合获得 10 点格挡。"),
      Common(2, "R-C02", "准备背包", "开战额外抽 2 张牌。"),
      Common(3, "R-C03", "小血瓶", "开战时恢复 2 点生命。"),
      Common(4, "R-C04", "铜质鳞片", "开战时获得 3 层荆棘。"),
      Common(5, "R-C05", "百年积木", "每战第一次实际损失生命时抽 3 张。"),
      Common(6, "R-C06", "开心小花", "每累计 3 个玩家回合，获得 1 点能量。"),
      Common(7, "R-C07", "灯笼", "每场战斗第 1 回合额外获得 1 点能量。"),
      Common(8, "R-C08", "意外光滑的石头", "开战时获得 1 点敏捷。"),
      Common(9, "R-C09", "奥利哈钢", "回合结束时若没有格挡，获得 6 点格挡。"),
      Common(10, "R-C10", "药水腰带", "药水栏容量增加 2 格。"),
      Common(11, "R-C11", "皇家枕头", "火堆休息时额外恢复 15 点生命。"),
      Common(12, "R-C12", "草莓", "拾取时最大生命值增加 7。"),
      Common(13, "R-C13", "打击木偶", "名称含「打击」的攻击牌每段额外造成 3 点伤害，含【究极打击】。"),
      Common(14, "R-C14", "玩具扑翼飞机", "每使用 1 瓶药水，恢复 5 点生命。"),
      Common(15, "R-C15", "金刚杵", "开战时获得 1 点力量。"),
      Common(16, "R-C16", "战纹涂料", "随机升级永久牌组中的 2 张技能牌。"),
      Common(17, "R-C17", "砺刃石", "随机升级永久牌组中的 2 张攻击牌。"),
      Common(18, "R-C18", "餐券", "每次进入商店恢复 15 点生命。"),
      Common(19, "R-C19", "昆虫标本", "精英战开场，敌人当前生命减少 25%，最大生命不变。"),
      Common(20, "R-C20", "发条靴", "每段攻击穿透格挡后若只剩 1～4 点伤害，提高至 5；0 点不触发。"),
      Common(21, "R-C21", "弹珠袋", "开战时对所有敌人各施加 1 层易伤。"),
      Common(22, "R-C22", "古茶具套装", "进入火堆后，下一场战斗首回合额外获得 2 点能量，不要求休息。"),
      Common(23, "R-C23", "五轮书", "每累计向永久牌组加入 5 张牌，恢复 20 点生命。"),
      Common(24, "R-C24", "护喉甲", "开战获得 4 层覆甲。"),
      Common(25, "R-C25", "摆动球", "每累计 3 个玩家回合，额外抽 1 张牌。"),
      Common(26, "R-C26", "节日拉炮", "开战时对所有敌人各造成 9 点遗物伤害。"),
      Common(27, "R-C27", "红面具", "开战时对所有敌人各施加 1 层虚弱。"),
      Common(28, "R-C28", "紫水晶茄子", "每场有常规金币奖励的战斗胜利后额外获得 15 金币。最终 Boss 不追加。"),
      Common(29, "R-C29", "陶瓷小鱼", "每向永久牌组加入 1 张牌，获得 9 金币。"),
      Common(30, "R-C30", "赤牛", "每场战斗第一张攻击牌每段额外造成 8 点伤害。"),
      Common(31, "R-C31", "孙子兵法", "本回合未打出攻击牌时，下回合额外获得 1 点能量。"),
      Common(32, "R-C32", "捕梦网", "火堆休息照常恢复生命，之后额外提供一次可跳过的卡牌奖励。"),
      Common(33, "R-C33", "双节棍", "每累计打出 10 张攻击牌，获得 1 点能量。"),
      Common(34, "R-C34", "御守", "抵消接下来两次向永久牌组加入诅咒牌，每张用 1 次。"),
      Common(35, "R-C35", "钢笔尖", "累计每第 10 张攻击牌造成双倍伤害。"),
      Common(36, "R-C36", "巨口储蓄罐", "每进入新楼层获得 12 金币，直到首次在商店消费。"),

      Uncommon(1, "R-U01", "地精之角", "每当 1 名敌人真正死亡，获得 1 点能量并抽 1 张牌。"),
      Uncommon(2, "R-U02", "船夹板", "每战第 2 回合开始获得 14 点格挡。"),
      Uncommon(3, "R-U03", "墨水瓶", "每累计打出 10 张牌，抽 1 张。"),
      Uncommon(4, "R-U04", "手里剑", "同回合每打出 3 张攻击牌，获得 1 点力量。"),
      Uncommon(5, "R-U05", "开信刀", "同回合每打出 3 张技能牌，对所有敌人各造成 5 点伤害。"),
      Uncommon(6, "R-U06", "带骨肉", "战斗胜利时生命不高于最大值的一半，恢复 12 点生命。"),
      Uncommon(7, "R-U07", "水银沙漏", "每个己方回合开始，对所有敌人各造成 3 点伤害。"),
      Uncommon(8, "R-U08", "熔火之蛋", "新加入永久牌组的攻击牌自动升级。"),
      Uncommon(9, "R-U09", "干瘪之手", "每打出 1 张能力牌，随机使 1 张可降费手牌本回合变为 0 费。"),
      Uncommon(10, "R-U10", "精致折扇", "同回合每打出 3 张攻击牌，获得 4 点格挡。"),
      Uncommon(11, "R-U11", "缩放仪", "每场 Boss 战开始恢复 25 点生命，含最终巨龙。"),
      Uncommon(12, "R-U12", "问号牌", "每组战后卡牌奖励多展示 1 张候选，领取上限不变。"),
      Uncommon(13, "R-U13", "毒素之蛋", "新加入永久牌组的技能牌自动升级。"),
      Uncommon(14, "R-U14", "白兽雕像", "将原本有药水掉落判定的战斗改为必掉 1 瓶，不额外发第二瓶。"),
      Uncommon(15, "R-U15", "永冻冰晶", "每场战斗第一次打出能力牌时获得 7 点格挡。"),
      Uncommon(16, "R-U16", "黑石护符", "每实际获得 1 张诅咒，最大生命增加 6。"),
      Uncommon(17, "R-U17", "永恒羽毛", "进入火堆时，永久牌组每满 5 张恢复 3 点生命。"),
      Uncommon(18, "R-U18", "冻结之蛋", "新加入永久牌组的能力牌自动升级。"),
      Uncommon(19, "R-U19", "苦无", "同回合每打出 3 张攻击牌，获得 1 点敏捷。"),
      Uncommon(20, "R-U20", "梨子", "拾取时最大生命值增加 10。"),
      Uncommon(21, "R-U21", "日晷", "每累计将弃牌堆洗回抽牌堆 3 次，获得 2 点能量。"),
      Uncommon(22, "R-U22", "圆顶礼帽", "获得的金币增加 25%。"),
      Uncommon(23, "R-U23", "烛台", "每战第 2 回合开始额外获得 2 点能量。"),
      Uncommon(24, "R-U24", "金纸", "每累计消耗 5 张牌，抽 1 张牌。"),
      Uncommon(25, "R-U25", "锁镰", "同回合每打出 3 张攻击牌，对随机存活敌人造成 6 点伤害。"),
      Uncommon(26, "R-U26", "招财异鱼", "每向永久牌组加入 1 张牌，获得 15 金币。"),
      Uncommon(27, "R-U27", "微型大炮", "升级攻击牌每段额外造成 3 点伤害。"),
      Uncommon(28, "R-U28", "招架盾", "回合结束时若至少有 10 点格挡，对随机存活敌人造成 6 点伤害。"),
      Uncommon(29, "R-U29", "活动星图", "每进入一个问号节点，恢复 5 点生命。"),
      Uncommon(30, "R-U30", "爬行动物饰品", "战斗中每使用 1 瓶药水，获得 3 点临时力量。"),
      Uncommon(31, "R-U31", "波纹水盆", "回合结束时若本回合未打出攻击牌，获得 4 点格挡。"),
      Uncommon(32, "R-U32", "闪亮口红", "每战第 3 回合开始获得 1 点力量和 1 点敏捷。"),
      Uncommon(33, "R-U33", "碎石钻", "开战时随机升级本人抽牌堆中的 2 张牌，仅本场有效。"),
      Uncommon(34, "R-U34", "小邮箱", "火堆休息后获得 2 瓶随机药水。"),
      Uncommon(35, "R-U35", "音叉", "每累计打出 10 张技能牌，获得 7 点格挡。"),
      Uncommon(36, "R-U36", "臂甲", "每场战斗中第一次通过卡牌获得的格挡翻倍。"),

      Rare(1, "R-R01", "不休陀螺", "自己的行动阶段手牌变空时抽 1 张牌。"),
      Rare(2, "R-R02", "冰淇淋", "本场战斗中未用完的能量留到下回合。"),
      Rare(3, "R-R03", "螺类化石", "每场战斗抵消第一次原本会发生的生命损失。"),
      Rare(4, "R-R04", "赌博筹码", "每场战斗起手抽完后，可弃任意张手牌，再抽等量的牌。"),
      Rare(5, "R-R05", "壶铃", "在火堆可用本次行动训练，此后每战开场多 1 点力量。整局最多训练 3 次。"),
      Rare(6, "R-R06", "怀表", "本回合打出的牌不超过 3 张，下回合额外抽 3 张。"),
      Rare(7, "R-R07", "历石", "每场战斗第 7 个玩家回合结束时，对所有敌人各造成 52 点伤害。"),
      Rare(8, "R-R08", "钨合金棍", "每次即将损失生命时少损失 1 点，最低为 0。"),
      Rare(9, "R-R09", "蜥蜴尾巴", "本局首次触发时，免于死亡并恢复至最大生命的 50%。整局限一次。"),
      Rare(10, "R-R10", "斗篷扣", "回合结束时，每有 1 张手牌获得 1 点格挡。"),
      Rare(11, "R-R11", "鸟面瓮", "每打出 1 张能力牌，恢复 2 点生命。"),
      Rare(12, "R-R12", "外卡钳", "回合开始时只失去 15 点格挡，不低于 0，剩余保留。"),
      Rare(13, "R-R13", "舵盘", "每战第 3 回合开始获得 18 点格挡。"),
      Rare(14, "R-R14", "枯木树枝", "每实际消耗 1 张牌，将 1 张随机角色牌加入手牌。"),
      Rare(15, "R-R15", "毒巫娃娃", "每场战斗开始时，永久牌组中每有 1 张诅咒，获得 1 点力量。"),
      Rare(16, "R-R16", "生姜", "免疫虚弱，不影响脆弱和易伤。"),
      Rare(17, "R-R17", "香炉", "每累计 6 个玩家回合，获得 1 层无实体。"),
      Rare(18, "R-R18", "芒果", "拾取时最大生命值增加 14。"),
      Rare(19, "R-R19", "古钱币", "拾取时获得 300 金币。"),
      Rare(20, "R-R20", "鸟居", "每段攻击穿透格挡后若剩余 1～5 点伤害，降为 1 点。"),
      Rare(21, "R-R21", "萝卜", "免疫脆弱，不影响虚弱和易伤。"),
      Rare(22, "R-R22", "风箱", "每战起手时升级手中所有可升级牌，仅本场有效。"),
      Rare(23, "R-R23", "吊灯", "每战第 3 回合开始额外获得 3 点能量。"),
      Rare(24, "R-R24", "棋子", "每打出 1 张能力牌，抽 1 张牌。"),
      Rare(25, "R-R25", "骇人头盔", "每打出 1 张实际消耗至少 2 能量的牌，获得 4 点格挡。"),
      Rare(26, "R-R26", "彩虹戒指", "每回合首次集齐攻击、技能、能力三种出牌，获得 1 点力量和 1 点敏捷。"),
      Rare(27, "R-R27", "剃刀牙", "每次打出攻击牌或技能牌后，将该实例升级，仅本场有效。"),
      Rare(28, "R-R28", "坚固钳子", "回合开始时保留上回合剩余格挡中的至多 10 点。"),
      Rare(29, "R-R29", "不安油灯", "每战首张成功对敌施加减益的牌，其成功施加的减益数值翻倍，直接伤害不变。"),
      Rare(30, "R-R30", "烦人机关盒", "每场战斗起手生成 1 张随机角色牌加入手牌，本回合免能量打出。"),
      Rare(31, "R-R31", "白星", "精英战胜利后，额外提供 1 组稀有角色牌奖励。"),

      // 角色常规遗物按角色稿顺序编号。效果为角色稿所引索引的规则摘要，不代表已接入。
      {RelicDefinitionId{5401}, "R-I01", "红头骨", RelicSource::Regular, Rarity::Common, CardPool::Ironclad,
       "生命不超过上限的一半时，额外拥有 3 点力量。"},
      {RelicDefinitionId{5402}, "R-I02", "纸蛙", RelicSource::Regular, Rarity::Uncommon, CardPool::Ironclad,
       "敌人易伤的增伤倍率从 50% 提高至 75%。"},
      {RelicDefinitionId{5403}, "R-I03", "自成型黏土", RelicSource::Regular, Rarity::Uncommon, CardPool::Ironclad,
       "战斗中每次失血，为下回合积累 3 点格挡。"},
      {RelicDefinitionId{5404}, "R-I04", "卡戎之灰", RelicSource::Regular, Rarity::Rare, CardPool::Ironclad,
       "每消耗一张牌，所有敌人各受 3 点伤害。"},
      {RelicDefinitionId{5405}, "R-I05", "恶魔之舌", RelicSource::Regular, Rarity::Rare, CardPool::Ironclad,
       "己方回合内首次失血后，恢复本次损失的生命。"},
      {RelicDefinitionId{5406}, "R-I06", "损毁头盔", RelicSource::Regular, Rarity::Rare, CardPool::Ironclad,
       "每战首次获得的力量翻倍。"},

      {RelicDefinitionId{5501}, "R-S01", "异蛇头骨", RelicSource::Regular, Rarity::Common, CardPool::Silent,
       "向敌人施毒时额外附加 1 层。"},
      {RelicDefinitionId{5502}, "R-S02", "忍术卷轴", RelicSource::Regular, Rarity::Uncommon, CardPool::Silent,
       "每战开始时往手牌加入 3 张小刀。"},
      {RelicDefinitionId{5503}, "R-S03", "铜钹", RelicSource::Regular, Rarity::Uncommon, CardPool::Silent,
       "己方回合每弃一张牌，对随机敌人造成 3 点伤害。"},
      {RelicDefinitionId{5504}, "R-S04", "纸鹤", RelicSource::Regular, Rarity::Rare, CardPool::Silent,
       "敌人虚弱的减伤比例从 25% 提高至 40%。"},
      {RelicDefinitionId{5505}, "R-S05", "结实绷带", RelicSource::Regular, Rarity::Rare, CardPool::Silent,
       "己方回合每弃一张牌，获得 3 点格挡。"},
      {RelicDefinitionId{5506}, "R-S06", "螺线飞镖", RelicSource::Regular, Rarity::Rare, CardPool::Silent,
       "每次打出小刀，本回合敏捷增加 1 点。"},

      Shop(1, "SH01", "大锅", "获得时提供 5 瓶随机药水，可分别领取、替换或放弃。"),
      Shop(2, "SH02", "化学物X", "X 费牌的效果按 X＋2 结算，不增加能量消耗。"),
      Shop(3, "SH03", "齿轮工艺品", "每场战斗开始时获得 1 层人工制品。"),
      Shop(4, "SH04", "多利之镜", "选择永久牌组中的 1 张牌，加入 1 张相同升级形态的独立副本。"),
      Shop(5, "SH05", "冻结之眼", "查看抽牌堆时，按实际抽取顺序显示自己的牌。"),
      Shop(6, "SH06", "手钻", "攻击击破敌人格挡后，对该敌人施加 2 层易伤。"),
      Shop(7, "SH07", "李家华夫饼", "最大生命值增加 7，随后将当前生命恢复至新上限。"),
      Shop(8, "SH08", "医药箱", "原本不可打出的状态牌可按 0 费打出，打出后消耗。"),
      Shop(9, "SH09", "商会会员卡", "商店卡牌、遗物、药水和删牌服务均打五折。"),
      Shop(10, "SH10", "橙色药丸", "同回合内打出过攻击、技能和能力牌各至少 1 张后，清除自身减益。"),
      Shop(11, "SH11", "星系仪", "获得 5 组独立选牌奖励，每组至多选 1 张。"),
      Shop(12, "SH12", "勇气投石索", "每场精英战开始时获得 2 点力量。"),
      Shop(13, "SH13", "奇怪的勺子", "因打出而应消耗的牌，有 50% 概率改为进入弃牌堆。"),
      Shop(14, "SH14", "算盘", "每次将弃牌堆洗入抽牌堆时，获得 6 点格挡。"),
      Shop(15, "SH15", "工具箱", "每场战斗开始时，从 3 张随机无色牌中选 1 张加入手牌。"),

      {kBrimstone, "SH-I01", "硫磺", RelicSource::Shop, Rarity::Special, CardPool::Ironclad,
       "每个玩家回合开始时，持有者获得2点力量，所有敌人获得1点力量"},
      {kTwistedFunnel, "SH-S01", "扭曲漏斗", RelicSource::Shop, Rarity::Special, CardPool::Silent,
       "每场战斗开始时，对所有敌人施加4层中毒"},
  }};
  return catalog;
}

const RelicInfo* FindRelicInfo(battle::RelicDefinitionId id) {
  for (const auto& entry : RelicCatalog()) {
    if (entry.id == id) return &entry;
  }
  return nullptr;
}

}  // namespace cts::content
