/***************************************************************************
  文件名称：CardDescriptions.cpp
  功    能：实现生成卡牌、选项及状态的中文说明。
  调用关系：BattleFacadeAdapter、GameSession、AdvancedCardsTests 引用本文件的实现，
            主要使用 AdvancedCards、Definitions 中的声明。
  说    明：对应 CardDescriptions.h 的接口，文件内辅助逻辑服务于生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
#include "Content/CardDescriptions.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using cards::Rule;
using std::to_string;

/***************************************************************************
  类型名称：StatusText
  功    能：保存状态文本相关的编号、使用Points。
  说    明：包含 id、usesPoints 字段。
 ***************************************************************************/
struct StatusText {
  StatusTypeId id;
  const char* name;
  const char* explanation;
  bool usesPoints;
};

/***************************************************************************
  类型名称：Ability
  功    能：为能力定义类型别名。
  说    明：对应 PlayerAbility，用于游戏内容中的能力。
 ***************************************************************************/
using Ability = PlayerAbility;
/***************************************************************************
  函数名称：PlayerText
  功    能：计算状态文本中的玩家文本。
  输入参数：id：待定位的能力；name：卡牌的显示名称；explanation：文本参数。
  返 回 值：状态文本。
  说    明：处理过程中调用 PlayerAbilityId。
 ***************************************************************************/
constexpr StatusText PlayerText(Ability id, const char* name,
                                const char* explanation) {
  return {PlayerAbilityId(id), name, explanation, false};
}

constexpr StatusText kPlayerAbilities[] = {
    PlayerText(Ability::KeepBlock, "壁垒", "每回合开始时，不清除剩余格挡。"),
    PlayerText(Ability::KeepBlockNext, "保留格挡",
               "接下来#次轮初不清除剩余格挡。"),
    PlayerText(Ability::KeepHand, "计划妥当",
               "回合结束时保留手牌；虚无仍消耗，主动弃置仍生效。"),
    PlayerText(Ability::KeepHandThisTurn, "留手",
               "本回合结束时保留手牌；虚无仍消耗。"),
    PlayerText(Ability::NoDraw, "停止抽牌", "本回合不能再抽牌。"),
    PlayerText(Ability::FocusGuard, "不动心",
               "本回合不会因敌人的攻击失去专注。"),
    PlayerText(Ability::NoCardBlock, "应急按钮",
               "持续期间不能通过卡牌为自己获得格挡。"),
    PlayerText(Ability::DoubleBlock, "格挡翻倍",
               "本回合接下来获得的格挡翻倍，已获得的格挡不变。"),
    PlayerText(Ability::AttackBoost, "攻击翻倍", "本回合造成的攻击伤害翻倍。"),
    PlayerText(Ability::AttackBoostNext, "蓄势待发",
               "下回合开始时获得攻击翻倍，持续到该回合结束。"),
    PlayerText(Ability::Colossus, "巨像",
               "本回合有易伤的敌人对你的攻击伤害降低50%。"),
    PlayerText(Ability::FreeAttack, "免费攻击",
               "接下来#张非X费攻击牌免费；未用次数跨回合保留。"),
    PlayerText(Ability::FreeSkill, "免费技能",
               "接下来#张非X费技能牌免费；未用次数跨回合保留。"),
    PlayerText(Ability::ReplayAttack, "攻击重放",
               "本回合接下来#张攻击牌各额外结算1次。"),
    PlayerText(Ability::ReplaySkill, "技能重放",
               "本回合接下来#张技能牌各额外结算1次。"),
    PlayerText(Ability::ReplayFirstAttack, "首攻重放",
               "本回合下一张攻击牌额外结算1次。"),
    PlayerText(
        Ability::SlySkills, "谋划专家",
        "每当你打出一张技能牌，该牌在本场战斗中获得奇巧：主动弃置时免费打出。"),
    PlayerText(Ability::Nostalgia, "怀旧",
               "每回合首张攻击牌或技能牌若未被消耗，结算后放到抽牌堆顶。"),
    PlayerText(Ability::NostalgiaSpent, "怀旧（已用）",
               "本回合已用掉首张牌返回的资格，下回合恢复。"),
    PlayerText(Ability::AutoStrikes, "地狱狂徒",
               "每当你抽到打击类牌，自动对随机敌人打出该牌。"),
    PlayerText(Ability::Corruption, "腐化",
               "你的非X费技能牌免费，打出的技能牌在结算后消耗。"),
    PlayerText(Ability::Cruelty, "残酷",
               "攻击易伤敌人时，额外增加#%伤害，与易伤的50%加成相加。"),
    PlayerText(Ability::FirstBlock, "坚定不移",
               "每回合首次通过卡牌为自己获得的格挡翻倍。"),
    PlayerText(Ability::FirstBlockSpent, "坚定不移（已用）",
               "本回合的首次卡牌格挡翻倍已用，下回合恢复。"),
    PlayerText(
        Ability::Bodyguard, "肉盾",
        "你受到的敌方攻击伤害增加50%；你的队友受到的敌方攻击伤害降低50%。"),
    PlayerText(Ability::ShivBonus, "精准", "每张小刀额外造成#点基础伤害。"),
    PlayerText(Ability::FirstShiv, "幻影之刃",
               "小刀获得保留；每回合首张小刀额外造成#点基础伤害。"),
    PlayerText(
        Ability::FirstShivSpent, "幻影之刃（已用）",
        "小刀仍获保留。本回合的首刀已打出，下回合的首刀额外造成#点基础伤害。"),
    PlayerText(Ability::PoisonTicks, "毒素加速",
               "敌人中毒触发时额外结算#次，每次按当前层数扣除生命并减少1层。"),
    PlayerText(Ability::Tracking, "追踪", "攻击虚弱敌人时，额外增加#%伤害。"),
    PlayerText(Ability::Flank, "夹击",
               "本回合，其他玩家对所标记的#名存活敌人造成的攻击伤害翻倍。"),
    PlayerText(Ability::RoninFeint, "真假难辨",
               "每回合常规抽牌后，依次选至多#张符合条件的手牌，将其变成佯攻。"),
    PlayerText(
        Ability::RoninFeintPlus, "真假难辨+",
        "每回合常规抽牌后，依次选至多#张符合条件的手牌，将其变成佯攻+。"),
    PlayerText(
        Ability::RoninFlow, "心流",
        "若敌人的攻击造成失血，只失去#点专注，不再清空。多次获得时取较低的失去值。"),
    PlayerText(Ability::RoninDelay, "无我形态",
               "敌方攻击延后至被攻击者下回合的回合末结算；到期时仍逐段处理。"),
    PlayerText(Ability::DeferredHits, "延迟受击",
               "有#段敌方攻击在倒计时到期的回合末结算，届时按顺序处理。"),
    PlayerText(Ability::OpeningBlock, "轮初格挡", "回合开始时，获得#点格挡。"),
    PlayerText(Ability::StoredBlock, "延伸",
               "下回合开始时，获得已记录的#点格挡。"),
    PlayerText(Ability::OpeningEnergy, "轮初能量",
               "触发时，在回合开始额外获得#点能量。"),
    PlayerText(Ability::OpeningDraw, "轮初抽牌",
               "触发时，在回合开始额外抽#张牌。"),
    PlayerText(Ability::DrawPenalty, "随机应变",
               "下回合开始时，常规抽牌数修正#张，最低为0。"),
    PlayerText(Ability::OpeningStrength, "恶魔形态",
               "每回合开始时，获得#点力量。"),
    PlayerText(Ability::OpeningDexterity, "幽魂代价",
               "每回合开始时，敏捷变化#点，即使幽魂已经消失也继续生效。"),
    PlayerText(Ability::OpeningHpLoss, "轮初失血",
               "每回合开始时，失去#点生命。"),
    PlayerText(Ability::OpeningVulnerable, "一醉方休",
               "每回合开始时，获得#层易伤。"),
    PlayerText(Ability::OpeningPoison, "轮初施毒",
               "每回合开始时，给予所有敌人#层中毒。"),
    PlayerText(Ability::OpeningShiv, "轮初小刀",
               "每回合开始时，将#张小刀加入手牌，手牌满时放入弃牌堆。"),
    PlayerText(
        Ability::Nightmare, "梦魇",
        "下回合开始时，将#张已选定牌的复制品加入手牌，手牌满时放入弃牌堆。"),
    PlayerText(
        Ability::GrowingDamage, "滚石",
        "每回合开始时对所有敌人造成伤害。下次造成#点伤害，以后每次增加5点。"),
    PlayerText(Ability::FocusDraw, "聚神",
               "每回合开始时，若有至少#点专注，额外抽1张牌。"),
    PlayerText(Ability::DiscardReturn, "似曾相识",
               "每回合开始时，随机将弃牌堆中的1张牌加入手牌。"),
    PlayerText(Ability::ReturnAttack, "攻击回收",
               "每回合开始时，从弃牌堆将1张攻击牌加入手牌。"),
    PlayerText(
        Ability::ReturnCard, "待回收",
        "下回合开始时，该牌若在弃牌堆或抽牌堆则返回手牌，手牌满时进入弃牌堆。"),
    PlayerText(Ability::Magnetism, "磁力",
               "每回合开始时，将1张随机无色牌加入手牌；手牌满时放入弃牌堆。"),
    PlayerText(Ability::AfterDrawExtra, "补牌后抽牌",
               "每回合常规抽牌后，再抽#张牌。"),
    PlayerText(Ability::AfterDrawDiscard, "补牌后弃牌",
               "每回合常规抽牌后，选#张手牌弃置。"),
    PlayerText(Ability::AfterDrawAutoPlay, "乱战",
               "每回合常规抽牌后，自动打出抽牌堆顶#张牌，随机指定合法目标。"),
    PlayerText(Ability::Entropy, "熵",
               "每回合常规抽牌后，选1张可变形的手牌，将其变成另一张随机卡牌。"),
    PlayerText(Ability::EndClearFocus, "居合代价",
               "本回合结束时，失去所有专注。"),
    PlayerText(Ability::EndBomb, "炸弹",
               "倒计时到期的回合结束时，对所有敌人造成#点伤害。"),
    PlayerText(Ability::EndRandomAttack, "轮末追击",
               "每回合结束时，从手牌随机打出1张攻击牌，随机指定合法目标。"),
    PlayerText(Ability::AttackBlock, "攻守兼备",
               "每打出1张攻击牌，额外获得#点格挡。"),
    PlayerText(Ability::PlayedBlock, "余像", "每打出1张牌，获得#点格挡。"),
    PlayerText(Ability::DefendBlock, "勒紧",
               "每打出1张防御类牌，额外获得#点格挡。"),
    PlayerText(
        Ability::ThirdAttackCopy, "第三击",
        "每回合打出第3张攻击牌时，将其复制品加入手牌，手牌满时放入弃牌堆。"),
    PlayerText(Ability::AttackFocus, "渐入佳境",
               "每打出1张攻击牌，获得#点专注。"),
    PlayerText(Ability::PlayedDamage, "群蛇形态",
               "每打出1张牌，对随机敌人造成#点伤害。"),
    PlayerText(
        Ability::EveryFifthDamage, "神气制胜",
        "同一回合每打出5张牌，对所有敌人造成#点伤害。回合换新时出牌计数清零。"),
    PlayerText(
        Ability::Calamity, "劫难",
        "每打出1张攻击牌，将1张随机攻击牌加入手牌，手牌满时放入弃牌堆。"),
    PlayerText(Ability::Thorns, "荆棘",
               "每次受到攻击，对攻击者造成#点反击伤害。"),
    PlayerText(Ability::RendAttacker, "斗笠格挡",
               "每次敌方行动首次攻击你时，给予攻击者#层撕裂，完全格挡也触发。"),
    PlayerText(Ability::DrawFocus, "头脑风暴",
               "每实际抽到1张牌，获得#点专注。"),
    PlayerText(Ability::DrawPoison, "抽牌施毒",
               "每实际抽到1张牌，给予所有敌人#层中毒。"),
    PlayerText(Ability::EveryTenthDrawEnergy, "自动化",
               "每实际抽到10张牌，获得#点能量；抽牌计数跨回合。"),
    PlayerText(Ability::DrawDamage, "抽牌追击",
               "玩家行动阶段每实际抽到1张牌，对所有敌人造成#点伤害。"),
    PlayerText(Ability::ExhaustBlock, "消耗护盾", "每消耗1张牌，获得#点格挡。"),
    PlayerText(Ability::ExhaustDraw, "消耗抽牌", "每消耗1张牌，抽#张牌。"),
    PlayerText(Ability::HpLossDamage, "失血反击",
               "你的回合内每次实际失去生命，对所有敌人造成#点伤害。"),
    PlayerText(Ability::HpLossStrength, "失血蓄力",
               "你的回合内每次实际失去生命，获得#点力量。"),
    PlayerText(Ability::FocusBlock, "化神为盾",
               "每当你获得专注，获得#点格挡。"),
    PlayerText(Ability::HitPoison, "命中施毒",
               "每段攻击使敌人实际失去生命时，给予该敌人#层中毒。"),
    PlayerText(Ability::ShuffleFetch, "计策",
               "每次洗牌后，从抽牌堆选1张牌加入手牌。"),
    PlayerText(Ability::GainBlockDamage, "格挡追击",
               "每当你实际获得格挡，对随机敌人造成#点伤害。"),
    PlayerText(Ability::DebuffDamage, "减益追击",
               "每次成功给予敌人减益，对该敌人造成#点伤害。"),
    PlayerText(Ability::VulnerableDraw, "易伤抽牌",
               "每次成功给予敌人易伤，抽#张牌。"),
    PlayerText(Ability::AllyAttackBlock, "协防",
               "每当队友完成一段攻击，获得#点格挡。"),
    PlayerText(Ability::BoundHpLoss, "紧勒",
               "每次再打出1张牌，已标记的敌人失去#点生命。"),
    PlayerText(Ability::WeakenOnAttack, "相持",
               "已标记的敌人每受到一段攻击，便失去#点临时力量。"),
    PlayerText(Ability::PoisonAllyTarget, "毒刃支援",
               "已指定的队友每段攻击使敌人失去生命时，给予该敌人#层中毒。"),
    PlayerText(Ability::ShuffleOnceDraw, "首次洗牌",
               "下次实际洗牌时，额外抽#张牌。"),
    PlayerText(Ability::PaidCardOnceEnergy, "首次高费牌",
               "下次付费打出费用至少为2的非X费牌时，获得#点能量。"),
};
static_assert(sizeof(kPlayerAbilities) / sizeof(*kPlayerAbilities) ==
              static_cast<std::uint32_t>(Ability::Count));

constexpr StatusText kStatuses[] = {
    {kPoisonStatus, "中毒",
     "行动开始时失去等同于中毒层数的生命，无视格挡。随后减少1层。", false},
    {kStrengthStatus, "力量",
     "每点力量使每段攻击的基础伤害增加1点。负值会降低伤害。", true},
    {kWeakStatus, "虚弱", "攻击伤害降低25%。自身行动结束时减少1层。", false},
    {kVulnerableStatus, "易伤",
     "受到的攻击伤害增加50%。自身行动结束时减少1层。", false},
    {kDexterityStatus, "敏捷",
     "每点敏捷使卡牌给予自己的格挡增加1点。负值会减少格挡。", true},
    {kFrailStatus, "脆弱",
     "通过卡牌为自己获得的格挡减少25%。自身行动结束时减少1层。", false},
    {kArtifactStatus, "人工制品", "每层抵消一次减益，无论该次施加多少层。",
     false},
    {kTemporaryStrengthStatus, "临时力量", "与力量相加，自身行动结束时清除。",
     true},
    {kFocusStatus, "专注",
     "每点专注使每段攻击的基础伤害增加1点，若目标有撕裂则改为增加2点。因敌人攻击失去生命时清空。",
     true},
    {kRendStatus, "撕裂",
     "攻击此目标时，每点专注使每段基础伤害增加2点，撕裂层数不影响加成。目标行动结束时减少1层。",
     false},
    {kTemporaryDexterityStatus, "临时敏捷", "与敏捷相加，自身行动结束时清除。",
     true},
    {kFanStatus, "刀扇", "本场战斗中，小刀的每次攻击作用于所有存活敌人。",
     false},
    {kRandomAimStatus, "目中无人",
     "打出需要指定一名敌人的牌时，由系统随机选择存活敌人。", false},
    {kPlatingStatus, "覆甲",
     "每回合结束时，获得等同于覆甲层数的格挡，随后减少1层。", false},
    {kPetrifyStatus, "石化",
     "每层使每回合的常规抽牌减少1张，最低为0。额外抽牌不受影响，持续到战斗结束。",
     false},
    {kIntangibleStatus, "无实体",
     "每次受到的生命损失最多为1点。下一回合开始结算完中毒后减少1层。", false},
    {kCardIntangibleStatus, "幽魂",
     "每次伤害造成的生命损失最多1点，不限制直接流失或支付生命。下回合开始结算中毒后减少1层。",
     false},
    {kReplayStrikeStatus, "重放",
     "名称含「打击」的牌额外执行对应次数。本场战斗持续。", false},
    {kRegenerationStatus, "再生",
     "行动结束时按层数恢复生命，随后减少1层。双人战斗只提高敌方每次恢复量，不增加层数。",
     false},
    {kBarricadeStatus, "壁垒", "开始行动时不清除剩余格挡。", false},
    {kCrownStatus, "冠冕",
     "每层使最终审判增加1段。每个玩家回合本体首次实际失去20点生命时破1冠。",
     false},
    {kRageStatus, "怒气", "以整招为单位累计，最多3层；失控冲撞会清空。", false},
    {kStaggeredStatus, "僵直",
     "下一招空过。米诺陶洛斯僵直时受到的攻击伤害增加50%，与易伤乘算；沉睡巨人惊醒时不增加承伤。",
     false},
    {kSleepingStatus, "打盹",
     "打盹期间减益照常施加、衰减，但效果暂停，醒来后剩余层数恢复生效。实际失血会提前惊醒，只消耗格挡不会。",
     false},
    {kDormantStatus, "沉睡",
     "沉睡期间减益照常施加、衰减，但效果暂停；醒来后剩余层数恢复生效。", false},
    {kMetallicizeStatus, "金属化",
     "沉睡行动结束时获得等同层数的格挡，苏醒时移除。", false},
    {kShatterStatus, "破碎", "每层使所受攻击伤害增加50%，本场持续。", false},
    {kFeigningViewStatus, "假死", "当前不能作为目标，满足条件后可以复活。",
     false},
    {kRitualStatus, "仪式", "每次自身回合结束时，获得等同层数的力量。", false},
    {kEscapedViewStatus, "逃离", "已离开本场战斗，不计为击杀。", false},
    {kMinionViewStatus, "爪牙", "首领死亡后立即退场。这样退场不计为击杀。",
     false},
    {kHearingStatus, "循声",
     "任一玩家本轮打出第三张牌时，消耗循声，本轮改为扑击所有存活玩家。", false},
    {kUndyingViewStatus, "不死",
     "尚可假死的次数。下一玩家回合结束时若还有敌人站立，生命上限增加4并回满；双人按章节倍率提高这4点。",
     false},
    {kAttackDexterityViewStatus, "调节气息",
     "这些敏捷可跨回合保留，在下一次打出攻击牌前失去。", true},
    {kDragonGreedViewStatus, "贪婪",
     "玩家回合结束时，每剩1能量使巨龙获得2永久力量，每剩1张手牌使巨龙获得2格挡。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Overload)},
     "过载", "蓄力后，若格挡耗尽，下一次待执行的冲撞会变为过载冲撞。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Probe)},
     "试探反应", "根据试探是否造成实际失血，调整后续招式。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Burn)},
     "灼烧", "用招式把灼伤牌放进玩家牌堆。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Supply)},
     "供气", "优先支援活着的风镐工；失去搭档后改变行动。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Demolition)},
     "爆破联动", "被炸药桶炸伤后下一次行动晕眩；死亡使尚未引爆的桶失效。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Barrel)},
     "定时引爆", "爆炸前一轮预警。被打倒也会引爆；连锁不重复引爆同一个桶。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Hearing)},
     "听觉", "有循声时，任一玩家同轮打出第三张牌就替换成全体扑击。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::FeignDeath)},
     "假死机制", "每只最多假死两次；全灭时取消待复活。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Reflection)},
     "晶体反冲", "蓄能时记录最高单段攻击失血，用于下一次反冲。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Imitate)},
     "模仿", "模仿回合的第一张实际出牌决定这一回合的招式。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Sleep)},
     "苏醒条件", "沉睡时不攻击。实际受伤或守钟人鸣钟会唤醒它。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Bell)},
     "鸣钟", "鸣钟可唤醒沉睡的石像鬼。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Steal)},
     "窃金", "偷走金币后试图逃跑；击倒可从战利品中拿回。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::ProtectThief)},
     "护巢", "窃金鼠存活时保护它，之后改变行动。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::ShieldBash)},
     "盾击",
     "盾牌猛击造成8点基础伤害，另加行动清盾前的剩余格挡；双人先将剩余格挡按倍率折回单人等价值。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Drain)},
     "吸血", "吸血撕咬每段造成实际失血时恢复生命。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Swordsman)},
     "镜廊联动", "倒影存活时分担其实际生命损失；剑士死亡倒影会退场。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Mirror)},
     "分担伤害",
     "分担剑士实际失血的25%，向下取整、无视自身格挡，最多分担当时生命。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Pendulum)},
     "钟摆", "从第二轮起按固定循环改变玩家的基础能量。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Shatter)},
     "洗牌映射", "玩家实际洗牌时触发映射，并给骑士带来力量和破碎。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Infection)},
     "传染源",
     "正常补牌后给手牌施加感染。打出感染牌时每层受到1点可格挡的非攻击伤害，原相邻手牌各加1层。医生死亡后不再主动感染。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Enrage)},
     "断角反应",
     "第一次降至半血或以下且仍存活时变为连续挥斧，此后每次挥斧再获得1力量。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Pride)},
     "自负", "自身回合开始结算伤害后若满血，增加永久力量。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Escort)},
     "仪仗护卫", "护卫的招式可保护金冠使者。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Fury)},
     "怒拳", "反击预告期间每段攻击实际使其失血时获得2临时力量，每轮最多3次。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Judgment)},
     "裁判", "执行审判时若还有人工制品，消耗1层并增加10基础伤害。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Train)},
     "驯兽", "有战狮时支援战狮；失去搭档后改变行动。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::LifeLink)},
     "生命链接", "只要同组有人站立，倒下的队友可复活；全灭取消。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Champion)},
     "血线锁血", "每条生命阈值锁血并变招一次，变招实际执行后解锁。", false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Imbalance)},
     "失衡",
     "比活着的同伴高至少10生命，或同伴已经死亡时，攻击额外增加10基础伤害。",
     false},
    {StatusTypeId{kMonsterAbilityStatusBase +
                  static_cast<std::uint32_t>(MonsterMechanic::Discipline)},
     "戒律", "每次实际打出当轮所禁牌型，祭司立即获得2永久力量。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Taotie)},
     "食欲", "召唤矿石，吞食存活矿石后获得相应增益；击倒矿石可阻止其被吞食。",
     false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Hematite)},
     "矿石", "配合饕餮的吞食，未吞食前可以被击倒。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Obsidian)},
     "矿石", "配合饕餮的吞食，未吞食前可以被击倒。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Medusa)},
     "蛇吻", "把有保留的诱惑塞入玩家抽牌堆。打出诱惑可以抽牌，但会获得石化。",
     false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Giant)},
     "惊醒",
     "减益可正常施加；打盹期间只暂停效果，不清除状态。实际失血会提前惊醒。",
     false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Mirror)},
     "观察与模仿", "观察回合记录最后实际打出的牌类型，以决定下一招。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Minotaur)},
     "怒气机制", "怒气满后会失控冲撞，随后进入僵直。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Angel)},
     "冠冕机制", "冠冕影响最终审判；本体达到本轮失血门槛会破一冠。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::CherubA)},
     "守护随从", "用守护保护天使；本体死亡后随从退场。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::CherubB)},
     "守护随从", "用守护保护天使；本体死亡后随从退场。", false},
    {StatusTypeId{kBossAbilityStatusBase +
                  static_cast<std::uint32_t>(BossMechanic::Dragon)},
     "巨龙第二阶段", "已进入第二条生命，不再获得贪婪的回合末收益。", false},
};

/***************************************************************************
  函数名称：FindStatus
  功    能：计算状态文本中的查找状态。
  输入参数：id：状态类型编号。
  返 回 值：状态文本指针，未找到时返回 nullptr。
  说    明：处理过程中调用 IsPlayerAbilityStatus、BasePlayerAbilityId。
 ***************************************************************************/
const StatusText* FindStatus(StatusTypeId id) {
  if (IsPlayerAbilityStatus(id)) {
    const auto base = BasePlayerAbilityId(id);
    for (const auto& status : kPlayerAbilities) {
      if (status.id == base) return &status;
    }
  }
  for (const auto& status : kStatuses) {
    if (status.id == id) return &status;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindForm
  功    能：查找卡牌形态。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：对应形态的费用和效果配置指针，未找到时返回 nullptr。
  说    明：处理过程中调用 FindCardInfo、card->CanPlayForm。
 ***************************************************************************/
const CardForm* FindForm(CardDefinitionId id, bool upgraded) {
  const auto* card = FindCardInfo(id);
  if (!card || !card->CanPlayForm(upgraded)) return nullptr;
  return upgraded ? &*card->playable->upgraded : &card->playable->base;
}

// 只合并相邻、同目标且数值相同的段数。不能把单体后接群攻写成两次单体。
/***************************************************************************
  函数名称：PrimitiveAt
  功    能：取得基础位于。
  输入参数：form：卡牌当前形态；index：目标索引；binding：绑定。
  返 回 值：T指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
template <typename T>
const T* PrimitiveAt(const CardForm& form, std::size_t index,
                     TargetBinding binding) {
  if (index >= form.effects.size()) return nullptr;
  const auto* spec = std::get_if<PrimitiveEffectSpec>(&form.effects[index]);
  return spec && spec->targets == binding ? std::get_if<T>(&spec->effect)
                                          : nullptr;
}

/***************************************************************************
  函数名称：ZoneName
  功    能：取得牌区名称。
  输入参数：domain：允许选择的目标范围。
  返 回 值：牌区名称对应的文本。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string ZoneName(TargetDomain domain) {
  switch (domain) {
    case TargetDomain::OwnHand:
      return "手牌";
    case TargetDomain::OwnDiscard:
      return "弃牌堆";
    case TargetDomain::OwnExhaust:
      return "消耗堆";
    case TargetDomain::OwnDraw:
      return "抽牌堆";
    case TargetDomain::GeneratedCards:
      return "候选牌";
    default:
      return {};
  }
}

// 白名单是定义集合，并非本次可选的实例列表；不要从恰好出现的几张牌猜筛选条件。
/***************************************************************************
  函数名称：FilterName
  功    能：取得筛选名称。
  输入参数：allowed：允许。
  返 回 值：筛选名称对应的文本。
  说    明：处理过程中调用 allowed->empty、FindCardInfo。
 ***************************************************************************/
std::string FilterName(
    const std::optional<std::vector<CardDefinitionId>>& allowed) {
  if (!allowed) return "牌";
  if (allowed->empty()) return {};
  bool attack = true, skill = true, power = true, nonAttack = true, rare = true;
  for (auto id : *allowed) {
    const auto* card = FindCardInfo(id);
    if (!card) return {};
    attack &= card->kind == CardKind::Attack;
    skill &= card->kind == CardKind::Skill;
    power &= card->kind == CardKind::Power;
    nonAttack &= card->kind != CardKind::Attack;
    rare &= card->rarity == Rarity::Rare;
  }
  if (attack) return "攻击牌";
  if (skill) return "技能牌";
  if (power) return "能力牌";
  if (rare) return "稀有牌";
  if (nonAttack) return "非攻击牌";
  return "符合条件的牌";
}

/***************************************************************************
  函数名称：PickText
  功    能：取得选择文本。
  输入参数：rule：限制候选和选择数量的规则；kind：本次操作的类别。
  返 回 值：选择文本对应的文本。
  说    明：处理过程中调用 ZoneName。
 ***************************************************************************/
std::string PickText(const TargetRule& rule, const std::string& kind) {
  const auto zone = ZoneName(rule.domain);
  if (zone.empty() || kind.empty()) return {};
  std::string count = to_string(rule.maxCount);
  if (rule.minCount != rule.maxCount) {
    count = rule.minCount == 0 ? "至多" + count
                               : to_string(rule.minCount) + "～" + count;
  }
  if (rule.domain == TargetDomain::OwnHand && kind == "牌")
    return "选" + count + "张手牌";
  return "从" + zone + "选" + count + "张" + kind;
}

/***************************************************************************
  函数名称：MoveText
  功    能：计算字符串中的移动文本。
  输入参数：destination：移动后的目标牌区；generated：是否生成，默认为 false。
  返 回 值：移动文本对应的文本。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string MoveText(CardZone destination, bool generated = false) {
  switch (destination) {
    case CardZone::Discard:
      return generated ? "放入弃牌堆" : "弃置";
    case CardZone::Exhaust:
      return "消耗";
    case CardZone::Draw:
      return "放到抽牌堆顶";
    case CardZone::Hand:
      return "加入手牌";
    default:
      return {};
  }
}

/***************************************************************************
  函数名称：CardName
  功    能：取得牌名称。
  输入参数：entry：当前记录。
  返 回 值：牌名称对应的文本。
  说    明：处理过程中调用 FindCardInfo、card->CanPlayForm。
 ***************************************************************************/
std::string CardName(CardGenerationEntry entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || !card->CanPlayForm(entry.upgraded)) return {};
  return "【" + std::string(card->name) + (entry.upgraded ? "+】" : "】");
}

/***************************************************************************
  函数名称：ChoiceText
  功    能：取得选择文本。
  输入参数：form：卡牌当前形态；index：目标索引；live：存活，默认为 nullptr。
  返 回 值：选择文本对应的文本。
  说    明：处理过程中调用 PickText、FilterName、MoveText。
 ***************************************************************************/
std::string ChoiceText(const CardForm& form, std::size_t index,
                       const TargetRule* live = nullptr) {
  const auto* request =
      PrimitiveAt<RequestChoiceSpec>(form, index, TargetBinding::Actor);
  const auto* move = PrimitiveAt<MoveChosenCardsSpec>(
      form, index + 1, TargetBinding::ChoiceTargets);
  if (!request || !move) return {};
  const auto pick = PickText(live ? *live : request->rule,
                             FilterName(request->allowedDefinitions));
  if (pick.empty() || move->selectOnly) return pick;
  const auto action = MoveText(move->destination);
  return action.empty() ? std::string{} : pick + action;
}

/***************************************************************************
  函数名称：AutomaticText
  功    能：取得自动文本。
  输入参数：spec：待解释的效果规格；transform：变换。
  返 回 值：自动文本对应的文本。
  说    明：处理过程中调用 ZoneName、FilterName、CardName。
 ***************************************************************************/
std::string AutomaticText(const AutomaticCardSelectionSpec& spec,
                          const TransformSelectedCardsSpec* transform) {
  const auto source = ZoneName(spec.domain);
  const auto kind = FilterName(spec.allowedDefinitions);
  if (source.empty() || kind.empty()) return {};
  const bool all = spec.mode == CardSelectionMode::All;
  const std::string count = all ? "所有" : "1张";
  const std::string random = all ? "" : "随机";
  const bool hand = spec.domain == TargetDomain::OwnHand;
  const auto cards = hand && !spec.allowedDefinitions
                         ? count + "手牌"
                         : (hand ? "手中的" : source + "中的") + count + kind;
  if (transform) {
    const auto name = CardName(transform->replacement);
    return name.empty() ? std::string{}
                        : random + "将" + cards + "原位变为" + name;
  }
  if (!spec.destination) return random + "选中" + cards;
  const auto action = MoveText(*spec.destination);
  if (action.empty()) return {};
  if (*spec.destination == CardZone::Exhaust ||
      *spec.destination == CardZone::Discard) {
    return random + action + cards;
  }
  return random + "将" + cards + action;
}

/***************************************************************************
  函数名称：GenerateText
  功    能：计算字符串中的生成文本。
  输入参数：spec：待解释的效果规格；target：效果作用的目标。
  返 回 值：生成文本对应的文本。
  说    明：处理过程中调用 CardName、FindCardInfo、card->CanPlayForm。
 ***************************************************************************/
std::string GenerateText(const GenerateCardsSpec& spec, TargetBinding target) {
  if (spec.pool.empty()) return {};
  std::string name;
  if (spec.pool.size() == 1) {
    name = CardName(spec.pool.front());
  } else {
    bool colorless = true;
    for (const auto& entry : spec.pool) {
      const auto* card = FindCardInfo(entry.definition);
      if (!card || !card->CanPlayForm(entry.upgraded)) return {};
      colorless &= card->pool == CardPool::Colorless;
    }
    name = colorless ? "随机无色牌" : "随机牌";
  }
  const auto action = MoveText(spec.destination, true);
  if (name.empty() || action.empty()) return {};
  const std::string who =
      target == TargetBinding::AllLivingPlayers ? "所有存活玩家各" : "";
  return who + (spec.destination == CardZone::Hand ? "将" : "生成") +
         to_string(spec.count) + "张" + name +
         (spec.destination == CardZone::Hand ? "" : "，") + action;
}

/***************************************************************************
  函数名称：TargetName
  功    能：取得目标名称。
  输入参数：target：效果作用的目标。
  返 回 值：目标名称对应的文本。
  说    明：用于游戏内容中的生成卡牌、选项及状态的中文说明。
 ***************************************************************************/
std::string TargetName(TargetBinding target) {
  switch (target) {
    case TargetBinding::Actor:
      return "你";
    case TargetBinding::CommandTargets:
      return "目标";
    case TargetBinding::CommandPlayer:
      return "指定队友";
    case TargetBinding::AllLivingPlayers:
      return "所有玩家";
    case TargetBinding::AllLivingEnemies:
      return "所有敌人";
    case TargetBinding::OtherLivingEnemies:
      return "其余敌人";
    case TargetBinding::RandomLivingEnemy:
      return "随机敌人";
    default:
      return {};
  }
}

/***************************************************************************
  函数名称：StatusChange
  功    能：取得状态变化。
  输入参数：change：本次变化；target：效果作用的目标。
  返 回 值：状态变化对应的文本。
  说    明：处理过程中调用 FindStatus、TargetName。
 ***************************************************************************/
std::string StatusChange(const ApplyStatusSpec& change, TargetBinding target) {
  const auto* status = FindStatus(change.status);
  const auto who = TargetName(target);
  if (!status || who.empty()) return {};
  const auto value = static_cast<std::int64_t>(change.stacks);
  if (status->usesPoints) {
    const bool temporary = change.status == kTemporaryStrengthStatus ||
                           change.status == kTemporaryDexterityStatus;
    const auto name = change.status == kTemporaryStrengthStatus ? "力量"
                      : change.status == kTemporaryDexterityStatus
                          ? "敏捷"
                          : status->name;
    return (target == TargetBinding::Actor ? "" : who) +
           (temporary ? "本回合" : "") + (value < 0 ? "失去" : "获得") +
           to_string(value < 0 ? -value : value) + "点" + name;
  }
  return (target == TargetBinding::Actor ? "获得" : "给予" + who) +
         to_string(value) + "层" + status->name;
}

// index 在返回前移到这句话消耗的最后一项；选择与移牌是一组，不拆成两条文案。
/***************************************************************************
  函数名称：DescribePrimitive
  功    能：生成基础的说明文本。
  输入参数：form：卡牌当前形态；index：目标索引；spec：待解释的效果规格。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 TargetName、StatusChange、FindStatus。
 ***************************************************************************/
std::string DescribePrimitive(const CardForm& form, std::size_t& index,
                              const PrimitiveEffectSpec& spec) {
  const auto& effect = spec.effect;
  const auto target = spec.targets;
  const auto who = TargetName(target);
  if (const auto* repeat = std::get_if<RepeatedAttackSpec>(&effect)) {
    if (repeat->source == RepeatSource::Shiv)
      return "造成" + to_string(repeat->damage) + "点伤害";
  }
  if (const auto* hit = std::get_if<DealDamageSpec>(&effect)) {
    const auto start = index;
    while (const auto* next =
               PrimitiveAt<DealDamageSpec>(form, index + 1, target)) {
      if (next->amount != hit->amount) break;
      ++index;
    }
    const auto count = index - start + 1;
    const auto amount = to_string(hit->amount) + "点伤害";
    if (target == TargetBinding::RandomLivingEnemy) {
      return "攻击" + to_string(count) + "次，每次对随机敌人造成" + amount;
    }
    if (who.empty()) return {};
    const std::string prefix =
        target == TargetBinding::CommandTargets ? "" : "对" + who;
    return prefix + "造成" + amount +
           (count == 1 ? "" : to_string(count) + "次");
  }
  if (const auto* apply = std::get_if<ApplyStatusSpec>(&effect)) {
    const auto text = StatusChange(*apply, target);
    if (target != TargetBinding::RandomLivingEnemy || text.empty()) return text;
    const auto start = index;
    while (const auto* next =
               PrimitiveAt<ApplyStatusSpec>(form, index + 1, target)) {
      if (next->status != apply->status || next->stacks != apply->stacks) break;
      ++index;
    }
    return start == index
               ? text
               : "重复" + to_string(index - start + 1) + "次，每次" + text;
  }
  if (const auto* remove = std::get_if<RemoveStatusSpec>(&effect)) {
    const auto* status = FindStatus(remove->status);
    if (!status || who.empty()) return {};
    const auto amount = remove->count ? to_string(*remove->count) +
                                            (status->usesPoints ? "点" : "层")
                                      : std::string("全部");
    return "移除" + (target == TargetBinding::Actor ? "自身" : who) + amount +
           status->name;
  }
  if (std::holds_alternative<RequestChoiceSpec>(effect)) {
    const auto text = ChoiceText(form, index);
    if (text.empty()) return {};
    ++index;
    // 早有准备+ 是两次单选；合并文字但不暗示可以一次多选。
    std::size_t count = 1;
    while (ChoiceText(form, index + 1) == text) {
      index += 2;
      ++count;
    }
    return count == 1 ? text : "分" + to_string(count) + "次，每次" + text;
  }
  if (const auto* automatic =
          std::get_if<AutomaticCardSelectionSpec>(&effect)) {
    // 仅筛选后原位变牌是自动操作，不要写成要求玩家再选一次。
    const auto* transform = automatic->destination
                                ? nullptr
                                : PrimitiveAt<TransformSelectedCardsSpec>(
                                      form, index + 1, TargetBinding::Actor);
    if (transform) ++index;
    return AutomaticText(*automatic, transform);
  }
  if (const auto* potion = std::get_if<GeneratePotionSpec>(&effect))
    return potion->wine ? "获得1瓶酒（需空药水槽）"
                        : "获得1瓶随机药水（需空药水槽）";
  if (const auto* generate = std::get_if<GenerateCardsSpec>(&effect)) {
    return GenerateText(*generate, target);
  }
  if (const auto* copy = std::get_if<CopyCardsSpec>(&effect)) {
    const auto action = MoveText(copy->destination, true);
    if (action.empty()) return {};
    const std::string source =
        copy->source == CardCopySource::Resolving ? "本牌" : "每张所选牌";
    if (copy->count == 1) return "复制" + source + "，" + action;
    return "将" + source + "的" + to_string(copy->count) + "张复制品" + action;
  }
  if (const auto* transform =
          std::get_if<TransformSelectedCardsSpec>(&effect)) {
    const auto name = CardName(transform->replacement);
    return name.empty() ? std::string{} : "将所选牌原位变为" + name;
  }
  if (const auto* modify = std::get_if<ModifyCardsSpec>(&effect)) {
    if (modify->change != CardChange::Upgrade) return {};
    switch (modify->set) {
      case CardSet::Hand:
        return "本场战斗中升级所有手牌";
      case CardSet::LastSelection:
        return "本场战斗中升级所选牌";
      case CardSet::LastDrawn:
        return "本场战斗中升级本次抽到的牌";
      default:
        return {};
    }
  }
  if (const auto* damage = std::get_if<DirectDamageSpec>(&effect)) {
    if (who.empty()) return {};
    return "对" + who + "造成" + to_string(damage->amount) + "点非攻击伤害";
  }
  if (const auto* block = std::get_if<GainBlockSpec>(&effect)) {
    if (who.empty()) return {};
    return (target == TargetBinding::Actor ? "" : who) + "获得" +
           to_string(block->amount) + "点格挡";
  }
  if (const auto* draw = std::get_if<DrawCardsSpec>(&effect)) {
    if (draw->untilHandFull) return "抽牌直到手牌满";
    return "抽" + to_string(draw->count) + "张牌";
  }
  if (const auto* hp = std::get_if<PayHpSpec>(&effect))
    return "失去" + to_string(hp->amount) + "点生命";
  if (const auto* heal = std::get_if<HealSpec>(&effect))
    return "恢复" + to_string(heal->amount) + "点生命";
  if (const auto* energy = std::get_if<GainEnergySpec>(&effect)) {
    return "获得" + to_string(energy->amount) + "点能量";
  }
  return {};
}

// 动态规则只描述条件和参数，不用空战斗视图求值，否则条件效果会显示为零或消失。
/***************************************************************************
  函数名称：DescribeRule
  功    能：生成规则的说明文本。
  输入参数：spec：待解释的效果规格。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 MoveText、CardName、CardId。
 ***************************************************************************/
std::string DescribeRule(const CustomEffectSpec& spec) {
  const auto rule = static_cast<Rule>(spec.rule);
  const auto& args = spec.arguments;
  if (args.size() > 2 && rule != Rule::GeneratePerExhaust) return {};
  const auto first = args.empty() ? std::string{} : to_string(args[0]);
  const auto second = args.size() < 2 ? std::string{} : to_string(args[1]);
  switch (rule) {
    case Rule::BlockDamage:
      return "造成等同于你当前格挡的伤害";
    case Rule::DoubleVulnerable:
      return "目标的易伤翻倍";
    case Rule::VulnerableDamage:
      return "造成" + first + "点伤害，目标每有1层易伤，伤害增加" + second +
             "点";
    case Rule::ExtraHitIfVulnerable:
      return "若目标有易伤，再造成" + first + "点伤害";
    case Rule::StrengthBlock:
      return "获得" + first + "点格挡，每点力量额外提供" + second + "点格挡";
    case Rule::VulnerableStrength:
      return "获得等同于目标当前易伤层数的力量";
    case Rule::ContinueOnAttack:
      return "抽到攻击牌就再抽1张，直到手牌满或抽到非攻击牌";
    case Rule::ExhaustDamage:
      return "造成" + first + "点伤害，你的消耗堆每有1张牌，伤害增加" + second +
             "点";
    case Rule::ExhaustThreshold:
      return "若你的消耗堆至少有" + first + "张牌，对所有敌人造成" + second +
             "点伤害";
    case Rule::AllyBlock:
      return "指定队友获得与你等量的格挡";
    case Rule::ExtraHitsAfterHpLoss:
      return "若你本回合失去过生命，再攻击" + second + "次，每次造成" + first +
             "点伤害";
    case Rule::BlockAfterExhaust:
      return "若你本回合消耗过牌，再获得" + first + "点格挡";
    case Rule::StrikeDamage:
      return "造成" + first + "点伤害。每张打击类牌使伤害增加" + second +
             "点（含本牌和消耗堆）";
    case Rule::BlockPerExhaust:
      return "每消耗1张牌，获得" + first + "点格挡";
    case Rule::HitsPerExhaust:
      return "每消耗1张牌，对目标造成" + first + "点伤害";
    case Rule::GeneratePerExhaust:
      // 首参数指定生成形态，其余是已发布候选定义，不在卡面上逐项列出。
      if (args.size() < 2) return {};
      return std::string("每消耗1张牌，将1张随机") + (args[0] ? "升级版" : "") +
             "战士奖励牌" + MoveText(CardZone::Hand, true);
    case Rule::PoisonIfPoisoned:
      return "若目标已中毒，再给予其" + first + "层中毒";
    case Rule::HitsPerSkill:
      return "手中每有1张技能牌，就对目标造成" + first + "点伤害";
    case Rule::HandPenalty:
      return "造成" + first + "点伤害。每有1张其他手牌，伤害减少" + second +
             "点";
    case Rule::BlockOnDrawnSkill:
      return "若抽到技能牌，获得" + first + "点格挡";
    case Rule::EnemyPoisonBlock:
      return "按存活敌人的中毒总层数获得格挡";
    case Rule::BattleDrawDamage:
      return "造成1点伤害。本场战斗中，你每抽1张牌，此牌伤害增加1点";
    case Rule::RoundDiscardDamage:
      return "造成" + first + "点伤害。本回合你每弃1张牌，此牌伤害增加" +
             second + "点";
    case Rule::DrawPerDiscard:
      return "每弃置1张牌，抽1张牌";
    case Rule::ShivsPerDiscard: {
      if (args.size() != 1) return {};
      const auto name = CardName({CardId(CardPool::Special, 2), args[0] != 0});
      if (name.empty()) return {};
      return "每弃置1张牌，将1张" + name + MoveText(CardZone::Hand, true);
    }
    case Rule::FocusBlock:
      return "按专注点数获得格挡";
    case Rule::HitWithoutFocus:
      return "若你没有专注，造成" + first + "点伤害";
    case Rule::FocusPenalty:
      return "获得" + first + "点格挡。每有1点专注，少获得1点格挡";
    case Rule::FocusOnKill:
      return "若击杀目标，获得" + first + "点专注";
    case Rule::DrawOnRend:
      if (args.size() != 2) return {};
      return "造成" + first + "点伤害2次。若攻击前目标有撕裂，抽" + second +
             "张牌";
    case Rule::GainWithoutFocus:
      return "若你没有专注，获得" + first + "点专注";
    case Rule::SpendFocus:
      return "消耗至多" + first + "点专注，每消耗1点获得" + second + "点格挡";
    case Rule::ConvertFocus:
      return "失去所有专注，获得等量力量";
    case Rule::DrawnEnergy:
      return "本次抽到的牌每有1费，获得1点能量";
    case Rule::TopCardBonus:
      return "放回攻击牌，所有敌人本回合失去" + first +
             "点力量；放回其他牌，获得1点能量";
    case Rule::BlockPerDiscard:
      return "每弃置1张牌，获得" + first + "点格挡";
    case Rule::LeftmostDamage:
      return "造成" + first + "点伤害。此牌在手牌最左侧时，基础伤害为3倍";
    case Rule::DrawPileDamage:
      return "造成等同于你当前抽牌堆张数的伤害";
    case Rule::DrawWithoutAttack:
      return "若手中没有攻击牌，抽" + first + "张牌";
    case Rule::DebuffDamage:
      return "造成" + first + "点伤害。目标每有1种减益，伤害增加" + second +
             "点";
    case Rule::EmptyHandBonus:
      return "若打出后手牌为空，抽" + first + "张牌并获得" + first + "点能量";
    case Rule::PriorPlays:
      return "造成等同于你本场战斗此前出牌张数的伤害";
  }
  return {};
}

}  // namespace

/***************************************************************************
  函数名称：StatusName
  功    能：取得状态名称。
  输入参数：id：状态类型编号。
  返 回 值：状态名称对应的文本。
  说    明：处理过程中调用 FindStatus。
 ***************************************************************************/
std::string StatusName(battle::StatusTypeId id) {
  const auto* status = FindStatus(id);
  return status ? status->name : "未知状态";
}

/***************************************************************************
  函数名称：DescribeStatus
  功    能：生成状态的说明文本。
  输入参数：id：状态类型编号。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 FindStatus、text.replace。
 ***************************************************************************/
std::string DescribeStatus(battle::StatusTypeId id) {
  const auto* status = FindStatus(id);
  std::string text = status ? status->explanation : "未知状态";
  if (const auto marker = text.find('#'); marker != std::string::npos)
    text.replace(marker, 1, "标示的");
  return text;
}

/***************************************************************************
  函数名称：DescribeStatus
  功    能：生成状态的说明文本。
  输入参数：id：状态类型编号；amount：本次数值变化量；remainingTurns：剩余回合。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 FindStatus、text.replace、IsPlayerAbilityStatus。
 ***************************************************************************/
std::string DescribeStatus(battle::StatusTypeId id, int amount,
                           std::optional<std::uint32_t> remainingTurns) {
  const auto* status = FindStatus(id);
  std::string text = status ? status->explanation : "未知状态";
  if (const auto marker = text.find('#'); marker != std::string::npos)
    text.replace(marker, 1, to_string(amount));
  if (id == kDragonGreedViewStatus && amount > kEnemyScalingDenominator) {
    text =
        "玩家回合结束时，每剩1能量使巨龙获得2永久力量。存活玩家的剩余手牌合计后，"
        "按每张2点基础格挡，再乘双人倍率并向上取整。";
  }
  if (IsPlayerAbilityStatus(id)) {
    if (const auto progress = PlayerAbilityUntilTrigger(id)) {
      const auto base = BasePlayerAbilityId(id);
      text +=
          "\n距下次触发还需" + to_string(progress) +
          (base == PlayerAbilityId(Ability::EveryFifthDamage) ? "次出牌。"
                                                              : "次实际抽牌。");
    }
  }
  if (remainingTurns)
    text += "\n剩余回合：" + to_string(*remainingTurns) + "（含本回合）。";
  return text;
}

/***************************************************************************
  函数名称：PlayerAbilityBadgeAmount
  功    能：玩家能力徽章数值。
  输入参数：id：状态类型编号；amount：本次数值变化量。
  返 回 值：玩家能力徽章数值对应的文本。
  说    明：处理过程中调用 IsPlayerAbilityStatus、FindStatus、BasePlayerAbilityId。
 ***************************************************************************/
std::string PlayerAbilityBadgeAmount(battle::StatusTypeId id, int amount) {
  const auto* status = IsPlayerAbilityStatus(id) ? FindStatus(id) : nullptr;
  if (!status ||
      std::string_view(status->explanation).find('#') == std::string_view::npos)
    return {};
  const auto base = BasePlayerAbilityId(id);
  return " " + to_string(amount) +
         (base == PlayerAbilityId(Ability::Cruelty) ||
                  base == PlayerAbilityId(Ability::Tracking)
              ? "%"
              : "");
}

/***************************************************************************
  函数名称：DescribeCardChoice
  功    能：生成牌选择的说明文本。
  输入参数：rule：限制候选和选择数量的规则。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 PickText。
 ***************************************************************************/
std::string DescribeCardChoice(const battle::TargetRule& rule) {
  return PickText(rule, "牌");
}

/***************************************************************************
  函数名称：DescribeCardChoice
  功    能：生成牌选择的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态；choiceIndex：选择索引；live：存活。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 FindForm、cards::AdvancedChoice、ChoiceText。
 ***************************************************************************/
std::string DescribeCardChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t choiceIndex,
                               const battle::TargetRule* live) {
  const auto* form = FindForm(id, upgraded);
  if (!form) return {};
  auto advanced = cards::AdvancedChoice(id, upgraded, choiceIndex);
  if (!advanced.empty() && !live) return advanced;
  for (std::size_t i = 0; i < form->effects.size(); ++i) {
    if (const auto* op =
            PrimitiveAt<ColorlessOperationSpec>(*form, i, TargetBinding::Actor);
        op && op->operation == ColorlessOperation::Discover) {
      if (choiceIndex == 0) {
        if (live && (live->domain != TargetDomain::GeneratedCards ||
                     live->minCount != 1 || live->maxCount != 1))
          return {};
        return advanced;
      }
      --choiceIndex;
      continue;
    }
    const auto* pile =
        PrimitiveAt<PileOperationSpec>(*form, i, TargetBinding::Actor);
    if (pile && pile->operation == PileOperation::SampleDraw) {
      if (choiceIndex == 0) {
        if (live && (live->domain != TargetDomain::OwnDraw ||
                     live->minCount != 1 || live->maxCount != 1))
          return {};
        return advanced;
      }
      --choiceIndex;
      continue;
    }
    const auto* request =
        PrimitiveAt<RequestChoiceSpec>(*form, i, TargetBinding::Actor);
    if (!request) continue;
    if (choiceIndex == 0) {
      // 洗牌等触发可能插入一次其他牌区的请求，不应误用当前出牌的提示。
      const auto& rule = request->rule;
      if (live &&
          (rule.domain != live->domain || rule.minCount != live->minCount ||
           rule.maxCount < live->maxCount ||
           (!advanced.empty() && rule.maxCount != live->maxCount)))
        return {};
      return advanced.empty() ? ChoiceText(*form, i, live) : advanced;
    }
    --choiceIndex;
  }
  return advanced;
}

/***************************************************************************
  函数名称：DescribeCard
  功    能：生成牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 FindForm、FindCardInfo、CardId。
 ***************************************************************************/
std::string DescribeCard(battle::CardDefinitionId id, bool upgraded) {
  const auto* form = FindForm(id, upgraded);
  if (!form) {
    const auto* card = FindCardInfo(id);
    if (!card) return "未知卡牌";
    return card->playable ? "此牌没有升级形态" : "此牌尚未开放";
  }
  if (id == CardId(CardPool::Ironclad, 307)) {
    return "造成" + to_string(upgraded ? 6 : 4) +
           "点伤害2次。随机消耗1张手牌中的攻击牌，本战此牌每段伤害增加其首段固定基础伤害。";
  }
  if (const auto* info = FindCardInfo(id);
      info && info->pool == CardPool::Silent) {
    switch (static_cast<unsigned>(id) & 0xffffu) {
      case 228:
        return "将" + to_string(upgraded ? 4 : 3) +
               "张小刀加入手牌。本战此牌减1费。";
      case 235:
        return std::string(upgraded ? "固有。" : "") +
               "出牌阶段，每抽1张牌，对所有敌人造成2点伤害。";
      case 304:
        return "造成" + to_string(upgraded ? 15 : 10) +
               "点伤害。以此牌真正击杀敌人，胜利后额外获得一组选牌奖励（需有战利品）。本牌消耗。";
      case 306:
        return "将" + to_string(upgraded ? 3 : 2) +
               "张墨影小刀加入手牌。墨影小刀命中时施加1层虚弱。";
      case 324:
        return "攻击虚弱敌人时，伤害增加50%。";
      case 405:
        return "奇巧。队友每段攻击让你获得" + to_string(upgraded ? 2 : 1) +
               "点格挡，完全格挡也计入。";
      case 502:
        return "获得" + to_string(upgraded ? 3 : 2) +
               "层幽魂。每回合开始时失去1点敏捷。";
    }
  }
  if (const auto* info = FindCardInfo(id);
      info && info->pool == CardPool::Ronin) {
    switch (static_cast<unsigned>(id) & 0xffffu) {
      case 101:
        return "造成" + to_string(upgraded ? 10 : 9) +
               "点伤害。此牌的专注伤害加成为" + to_string(upgraded ? 4 : 3) +
               "倍，与撕裂乘算。";
      case 115:
        return "选1张手牌放到抽牌堆顶。下回合开始时获得" +
               to_string(upgraded ? 2 : 1) + "点能量。";
      case 227:
        return "每回合正常抽牌后，选1张手中攻击牌变为【" +
               std::string(upgraded ? "佯攻+" : "佯攻") + "】。";
      case 308:
        return "因敌人攻击失血时，改为失去" + to_string(upgraded ? 3 : 4) +
               "点专注。专注受保护时不扣除。";
      case 310:
        return "敌人的攻击照常扣格挡，剩余失血延至你下回合结束。";
    }
  }
  std::string text = cards::DescribeAdvanced(id, upgraded);
  if (!text.empty()) return text;
  if (form->innate) text += "固有。";
  if (form->retain) text += "保留。";
  if (form->ethereal) text += "虚无。";
  if (form->unplayable) text += "不可打出。";
  if (form->deckBound) text += "不可消耗、复制、移除或变化。";
  if (form->playCondition == PlayCondition::OwnDrawEmpty)
    text += "抽牌堆为空时才能打出。";
  if (form->energyOnDraw)
    text += "抽到此牌时获得" + to_string(form->energyOnDraw) + "点能量。";
  for (std::size_t i = 0; i < form->effects.size(); ++i) {
    const auto& effect = form->effects[i];
    std::string part;
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect)) {
      part = DescribePrimitive(*form, i, *primitive);
    } else {
      const auto& custom = std::get<CustomEffectSpec>(effect);
      // 劫掠用多步续抽实现同一条规则，不能在卡面上重复九遍。
      if (custom.rule == static_cast<ContentRuleId>(Rule::ContinueOnAttack) &&
          i > 0) {
        const auto* previous =
            std::get_if<CustomEffectSpec>(&form->effects[i - 1]);
        if (previous && previous->rule == custom.rule) continue;
      }
      part = DescribeRule(custom);
    }
    // 新规格漏配时不返回看似完整的半句；全目录测试会报告具体的卡牌和形态。
    if (part.empty()) return {};
    text += part + "。";
  }
  if (form->exhaustOnPlay) text += "本牌消耗。";
  return text;
}

}  // namespace cts::content
