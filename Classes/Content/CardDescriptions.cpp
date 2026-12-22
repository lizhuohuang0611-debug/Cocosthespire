#include "Content/CardDescriptions.h"

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"
#include "Model/CardPiles.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using cards::Rule;
using std::to_string;

struct StatusText {
  StatusTypeId id;
  const char* name;
  const char* explanation;
  bool usesPoints;
};

constexpr StatusText kStatuses[] = {
    {kPoisonStatus, "中毒", "行动开始时失去等同于中毒层数的生命，无视格挡。随后减少1层。", false},
    {kStrengthStatus, "力量", "每点力量使每段攻击的基础伤害增加1点。负值会降低伤害。", true},
    {kWeakStatus, "虚弱", "攻击伤害降低25%。自身行动结束时减少1层。", false},
    {kVulnerableStatus, "易伤", "受到的攻击伤害增加50%。自身行动结束时减少1层。", false},
    {kDexterityStatus, "敏捷", "每点敏捷使卡牌给予自己的格挡增加1点。负值会减少格挡。", true},
    {kFrailStatus, "脆弱", "通过卡牌为自己获得的格挡减少25%。自身行动结束时减少1层。", false},
    {kArtifactStatus, "人工制品", "每层抵消一次减益，无论该次施加多少层。", false},
    {kTemporaryStrengthStatus, "临时力量", "与力量相加，自身行动结束时清除。", true},
    {kFocusStatus, "专注", "每点专注使每段攻击的基础伤害增加1点，若目标有撕裂则改为增加2点。因敌人攻击失去生命时清空。", true},
    {kRendStatus, "撕裂", "攻击此目标时，每点专注使每段基础伤害增加2点，撕裂层数不影响加成。目标行动结束时减少1层。", false},
    {kTemporaryDexterityStatus, "临时敏捷", "与敏捷相加，自身行动结束时清除。", true},
    {kFanStatus, "刀扇", "本场战斗中，小刀的每次攻击作用于所有存活敌人。", false},
    {kRandomAimStatus, "目中无人", "打出需要指定一名敌人的牌时，由系统随机选择存活敌人。", false},
    {kPlatingStatus, "覆甲", "每回合结束时，获得等同于覆甲层数的格挡，随后减少1层。", false},
    {kPetrifyStatus, "石化", "每层使每回合的常规抽牌减少1张，最低为0。额外抽牌不受影响，持续到战斗结束。", false},
    {kIntangibleStatus, "无实体", "每次受到的生命损失最多为1点。下一回合开始结算完中毒后减少1层。", false},
    {kReplayStrikeStatus, "重放", "名称含「打击」的牌额外执行对应次数。本场战斗持续。", false},
    {kRegenerationStatus, "再生", "行动结束时按层数恢复生命，随后减少1层。", false},
    {kBarricadeStatus, "壁垒", "开始行动时不清除剩余格挡。", false},
    {kCrownStatus, "冠冕", "每层使最终审判增加1段。每个玩家回合本体首次实际失去20点生命时破1冠。", false},
    {kRageStatus, "怒气", "以整招为单位累计，最多3层；失控冲撞会清空。", false},
    {kStaggeredStatus, "僵直", "下一招空过。米诺陶洛斯僵直时受到的攻击伤害增加50%，与易伤乘算；沉睡巨人惊醒时不增加承伤。", false},
    {kSleepingStatus, "打盹", "实际失去生命会提前惊醒。只消耗格挡不会唤醒。", false},
    {kDormantStatus, "沉睡", "沉睡时不攻击；执行苏醒僵直时移除沉睡和金属化。", false},
    {kMetallicizeStatus, "金属化", "沉睡行动结束时获得等同层数的格挡，苏醒时移除。", false},
    {kShatterStatus, "破碎", "每层使所受攻击伤害增加50%，本场持续。", false},
    {kFeigningViewStatus, "假死", "当前不能作为目标，满足条件后可以复活。", false},
    {kRitualStatus, "仪式", "每次自身回合结束时，获得等同层数的力量。", false},
    {kEscapedViewStatus, "逃离", "已离开本场战斗，不计为击杀。", false}};

const StatusText* FindStatus(StatusTypeId id) {
  for (const auto& status : kStatuses) {
    if (status.id == id) return &status;
  }
  return nullptr;
}

const CardForm* FindForm(CardDefinitionId id, bool upgraded) {
  const auto* card = FindCardInfo(id);
  if (!card || !card->CanPlayForm(upgraded)) return nullptr;
  return upgraded ? &*card->playable->upgraded : &card->playable->base;
}

// 只合并相邻、同目标且数值相同的段数。不能把单体后接群攻写成两次单体。
template <typename T>
const T* PrimitiveAt(const CardForm& form, std::size_t index, TargetBinding binding) {
  if (index >= form.effects.size()) return nullptr;
  const auto* spec = std::get_if<PrimitiveEffectSpec>(&form.effects[index]);
  return spec && spec->targets == binding ? std::get_if<T>(&spec->effect) : nullptr;
}

std::string ZoneName(TargetDomain domain) {
  switch (domain) {
    case TargetDomain::OwnHand: return "手牌";
    case TargetDomain::OwnDiscard: return "弃牌堆";
    case TargetDomain::OwnExhaust: return "消耗堆";
    case TargetDomain::OwnDraw: return "抽牌堆";
    default: return {};
  }
}

// 白名单是定义集合，并非本次可选的实例列表；不要从恰好出现的几张牌猜筛选条件。
std::string FilterName(const std::optional<std::vector<CardDefinitionId>>& allowed) {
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

std::string PickText(const TargetRule& rule, const std::string& kind) {
  const auto zone = ZoneName(rule.domain);
  if (zone.empty() || kind.empty()) return {};
  std::string count = to_string(rule.maxCount);
  if (rule.minCount != rule.maxCount) {
    count = rule.minCount == 0 ? "至多" + count : to_string(rule.minCount) + "～" + count;
  }
  if (rule.domain == TargetDomain::OwnHand && kind == "牌") return "选" + count + "张手牌";
  return "从" + zone + "选" + count + "张" + kind;
}

std::string MoveText(CardZone destination, bool generated = false) {
  switch (destination) {
    case CardZone::Discard: return generated ? "放入弃牌堆" : "弃置";
    case CardZone::Exhaust: return "消耗";
    case CardZone::Draw: return "放到抽牌堆顶";
    case CardZone::Hand: return generated ? "加入手牌，手牌满时改放入弃牌堆" : "加入手牌";
    default: return {};
  }
}

std::string CardName(CardGenerationEntry entry) {
  const auto* card = FindCardInfo(entry.definition);
  if (!card || !card->CanPlayForm(entry.upgraded)) return {};
  return "【" + std::string(card->name) + (entry.upgraded ? "+】" : "】");
}

std::string ChoiceText(const CardForm& form, std::size_t index, const TargetRule* live = nullptr) {
  const auto* request = PrimitiveAt<RequestChoiceSpec>(form, index, TargetBinding::Actor);
  const auto* move = PrimitiveAt<MoveChosenCardsSpec>(form, index + 1, TargetBinding::ChoiceTargets);
  if (!request || !move) return {};
  const auto pick = PickText(live ? *live : request->rule, FilterName(request->allowedDefinitions));
  if (pick.empty() || move->selectOnly) return pick;
  const auto action = MoveText(move->destination);
  return action.empty() ? std::string{} : pick + action;
}

std::string AutomaticText(const AutomaticCardSelectionSpec& spec,
                          const TransformSelectedCardsSpec* transform) {
  const auto source = ZoneName(spec.domain);
  const auto kind = FilterName(spec.allowedDefinitions);
  if (source.empty() || kind.empty()) return {};
  const bool all = spec.mode == CardSelectionMode::All;
  const std::string count = all ? "所有" : "1张";
  const std::string random = all ? "" : "随机";
  const bool hand = spec.domain == TargetDomain::OwnHand;
  const auto cards = hand && !spec.allowedDefinitions ? count + "手牌" :
                     (hand ? "手中的" : source + "中的") + count + kind;
  if (transform) {
    const auto name = CardName(transform->replacement);
    return name.empty() ? std::string{} : random + "将" + cards + "原位变为" + name;
  }
  if (!spec.destination) return random + "选中" + cards;
  const auto action = MoveText(*spec.destination);
  if (action.empty()) return {};
  if (*spec.destination == CardZone::Exhaust || *spec.destination == CardZone::Discard) {
    return random + action + cards;
  }
  return random + "将" + cards + action;
}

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
  const std::string who = target == TargetBinding::AllLivingPlayers ? "所有存活玩家各" : "";
  return who + "生成" + to_string(spec.count) + "张" + name + "，" + action;
}

std::string TargetName(TargetBinding target) {
  switch (target) {
    case TargetBinding::Actor: return "你";
    case TargetBinding::CommandTargets: return "目标";
    case TargetBinding::CommandPlayer: return "指定队友";
    case TargetBinding::AllLivingPlayers: return "所有玩家";
    case TargetBinding::AllLivingEnemies: return "所有敌人";
    case TargetBinding::OtherLivingEnemies: return "其余敌人";
    case TargetBinding::RandomLivingEnemy: return "随机敌人";
    default: return {};
  }
}

std::string StatusChange(const ApplyStatusSpec& change, TargetBinding target) {
  const auto* status = FindStatus(change.status);
  const auto who = TargetName(target);
  if (!status || who.empty()) return {};
  const auto value = static_cast<std::int64_t>(change.stacks);
  if (status->usesPoints) {
    const bool temporary = change.status == kTemporaryStrengthStatus ||
                           change.status == kTemporaryDexterityStatus;
    const auto name = change.status == kTemporaryStrengthStatus ? "力量" :
                      change.status == kTemporaryDexterityStatus ? "敏捷" : status->name;
    return who + (temporary ? "本回合" : "") + (value < 0 ? "失去" : "获得") +
           to_string(value < 0 ? -value : value) + "点" + name;
  }
  return (target == TargetBinding::Actor ? "你获得" : "给予" + who) +
         to_string(value) + "层" + status->name;
}

// index 在返回前移到这句话消耗的最后一项；选择与移牌是一组，不拆成两条文案。
std::string DescribePrimitive(const CardForm& form, std::size_t& index,
                              const PrimitiveEffectSpec& spec) {
  const auto& effect = spec.effect;
  const auto target = spec.targets;
  const auto who = TargetName(target);
  if (const auto* repeat = std::get_if<RepeatedAttackSpec>(&effect)) {
    if (repeat->source == RepeatSource::Shiv) return "造成" + to_string(repeat->damage) + "点伤害";
  }
  if (const auto* hit = std::get_if<DealDamageSpec>(&effect)) {
    const auto start = index;
    while (const auto* next = PrimitiveAt<DealDamageSpec>(form, index + 1, target)) {
      if (next->amount != hit->amount) break;
      ++index;
    }
    const auto count = index - start + 1;
    const auto amount = to_string(hit->amount) + "点伤害";
    if (target == TargetBinding::RandomLivingEnemy) {
      return "攻击" + to_string(count) + "次，每次对随机敌人造成" + amount;
    }
    if (who.empty()) return {};
    const std::string prefix = target == TargetBinding::CommandTargets ? "" : "对" + who;
    return prefix + "造成" + amount + (count == 1 ? "" : to_string(count) + "次");
  }
  if (const auto* apply = std::get_if<ApplyStatusSpec>(&effect)) {
    const auto text = StatusChange(*apply, target);
    if (target != TargetBinding::RandomLivingEnemy || text.empty()) return text;
    const auto start = index;
    while (const auto* next = PrimitiveAt<ApplyStatusSpec>(form, index + 1, target)) {
      if (next->status != apply->status || next->stacks != apply->stacks) break;
      ++index;
    }
    return start == index ? text : "重复" + to_string(index - start + 1) + "次，每次" + text;
  }
  if (const auto* remove = std::get_if<RemoveStatusSpec>(&effect)) {
    const auto* status = FindStatus(remove->status);
    if (!status || who.empty()) return {};
    const auto amount = remove->count ? to_string(*remove->count) + (status->usesPoints ? "点" : "层")
                                      : std::string("全部");
    return "移除" + (target == TargetBinding::Actor ? "自身" : who) + amount + status->name;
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
  if (const auto* automatic = std::get_if<AutomaticCardSelectionSpec>(&effect)) {
    // 仅筛选后原位变牌是自动操作，不要写成要求玩家再选一次。
    const auto* transform = automatic->destination ? nullptr :
        PrimitiveAt<TransformSelectedCardsSpec>(form, index + 1, TargetBinding::Actor);
    if (transform) ++index;
    return AutomaticText(*automatic, transform);
  }
  if (const auto* potion = std::get_if<GeneratePotionSpec>(&effect))
    return potion->wine ? "将一瓶酒加入你的药水栏（满栏时不生成）" : "获得1瓶随机药水（满栏时不生成）";
  if (const auto* generate = std::get_if<GenerateCardsSpec>(&effect)) {
    return GenerateText(*generate, target);
  }
  if (const auto* copy = std::get_if<CopyCardsSpec>(&effect)) {
    const auto action = MoveText(copy->destination, true);
    if (action.empty()) return {};
    const std::string source = copy->source == CardCopySource::Resolving ? "本牌" : "每张所选牌";
    return "将" + source + "的" + to_string(copy->count) + "张复制品" + action;
  }
  if (const auto* transform = std::get_if<TransformSelectedCardsSpec>(&effect)) {
    const auto name = CardName(transform->replacement);
    return name.empty() ? std::string{} : "将所选牌原位变为" + name;
  }
  if (const auto* modify = std::get_if<ModifyCardsSpec>(&effect)) {
    if (modify->change != CardChange::Upgrade) return {};
    switch (modify->set) {
      case CardSet::Hand: return "本场战斗中升级所有手牌";
      case CardSet::LastSelection: return "本场战斗中升级所选牌";
      case CardSet::LastDrawn: return "本场战斗中升级本次抽到的牌";
      default: return {};
    }
  }
  if (const auto* damage = std::get_if<DirectDamageSpec>(&effect)) {
    if (who.empty()) return {};
    return "对" + who + "造成" + to_string(damage->amount) + "点非攻击伤害";
  }
  if (const auto* block = std::get_if<GainBlockSpec>(&effect)) {
    if (who.empty()) return {};
    return (target == TargetBinding::Actor ? "" : who) + "获得" + to_string(block->amount) + "点格挡";
  }
  if (const auto* draw = std::get_if<DrawCardsSpec>(&effect)) {
    if (draw->count == CardPiles::kMaxHandSize) return "抽牌直到手牌满";
    return "抽" + to_string(draw->count) + "张牌";
  }
  if (const auto* hp = std::get_if<PayHpSpec>(&effect)) return "失去" + to_string(hp->amount) + "点生命";
  if (const auto* heal = std::get_if<HealSpec>(&effect)) return "恢复" + to_string(heal->amount) + "点生命";
  if (const auto* energy = std::get_if<GainEnergySpec>(&effect)) {
    return "获得" + to_string(energy->amount) + "点能量";
  }
  return {};
}

// 动态规则只描述条件和参数，不用空战斗视图求值，否则条件效果会显示为零或消失。
std::string DescribeRule(const CustomEffectSpec& spec) {
  const auto rule = static_cast<Rule>(spec.rule);
  const auto& args = spec.arguments;
  if (args.size() > 2 && rule != Rule::GeneratePerExhaust) return {};
  const auto first = args.empty() ? std::string{} : to_string(args[0]);
  const auto second = args.size() < 2 ? std::string{} : to_string(args[1]);
  switch (rule) {
    case Rule::BlockDamage: return "造成等同于你当前格挡的伤害";
    case Rule::DoubleVulnerable: return "使目标的易伤层数翻倍";
    case Rule::VulnerableDamage: return "造成" + first + "点伤害，目标每有1层易伤，伤害增加" + second + "点";
    case Rule::ExtraHitIfVulnerable: return "若目标有易伤，再造成" + first + "点伤害";
    case Rule::StrengthBlock: return "获得" + first + "点格挡，每点力量额外提供" + second + "点格挡";
    case Rule::VulnerableStrength: return "获得等同于目标当前易伤层数的力量";
    case Rule::ContinueOnAttack: return "每抽到攻击牌就再抽1张，直到手牌满或抽到非攻击牌";
    case Rule::ExhaustDamage: return "造成" + first + "点伤害，你的消耗堆每有1张牌，伤害增加" + second + "点";
    case Rule::ExhaustThreshold: return "若你的消耗堆至少有" + first + "张牌，对所有敌人造成" + second + "点伤害";
    case Rule::AllyBlock: return "指定队友获得与你当前格挡等量的格挡";
    case Rule::ExtraHitsAfterHpLoss:
      return "若你本回合失去过生命，再攻击" + second + "次，每次造成" + first + "点伤害";
    case Rule::BlockAfterExhaust: return "若你本回合消耗过牌，再获得" + first + "点格挡";
    case Rule::StrikeDamage: return "造成" + first + "点伤害。每张打击类牌使伤害增加" + second + "点，含本牌和消耗堆";
    case Rule::BlockPerExhaust: return "本次每消耗1张牌，获得" + first + "点格挡";
    case Rule::HitsPerExhaust: return "本次每消耗1张牌，就对目标造成" + first + "点伤害";
    case Rule::GeneratePerExhaust:
      // 首参数指定生成形态，其余是已发布候选定义，不在卡面上逐项列出。
      if (args.size() < 2) return {};
      return std::string("本次每消耗1张牌，生成1张随机") + (args[0] ? "升级版" : "") +
             "战士奖励牌" + MoveText(CardZone::Hand, true);
    case Rule::PoisonIfPoisoned: return "若目标已中毒，再给予其" + first + "层中毒";
    case Rule::HitsPerSkill: return "手中每有1张技能牌，就对目标造成" + first + "点伤害";
    case Rule::HandPenalty: return "造成" + first + "点伤害。每有1张其他手牌，伤害减少" + second + "点";
    case Rule::BlockOnDrawnSkill: return "若抽到技能牌，获得" + first + "点格挡";
    case Rule::EnemyPoisonBlock: return "获得等同于所有存活敌人中毒总层数的格挡";
    case Rule::BattleDrawDamage: return "造成1点伤害。本场战斗中，你每抽1张牌，此牌伤害增加1点";
    case Rule::RoundDiscardDamage: return "造成" + first + "点伤害。本回合你每弃1张牌，此牌伤害增加" + second + "点";
    case Rule::DrawPerDiscard: return "本次每弃置1张牌，抽1张牌";
    case Rule::ShivsPerDiscard: {
      if (args.size() != 1) return {};
      const auto name = CardName({CardId(CardPool::Special, 2), args[0] != 0});
      if (name.empty()) return {};
      return "本次每弃置1张牌，生成1张" + name + MoveText(CardZone::Hand, true);
    }
    case Rule::FocusBlock: return "获得等同于你专注点数的格挡";
    case Rule::HitWithoutFocus: return "若你没有专注，造成" + first + "点伤害";
    case Rule::FocusPenalty: return "获得" + first + "点格挡。每有1点专注，少获得1点格挡";
    case Rule::FocusOnKill: return "若击杀目标，获得" + first + "点专注";
    case Rule::DrawOnRend:
      if (args.size() != 2) return {};
      return "造成" + first + "点伤害2次。若攻击前目标有撕裂，抽" + second + "张牌";
    case Rule::GainWithoutFocus: return "若你没有专注，获得" + first + "点专注";
    case Rule::SpendFocus: return "消耗至多" + first + "点专注，每消耗1点获得" + second + "点格挡";
    case Rule::ConvertFocus: return "失去所有专注，获得等量力量";
    case Rule::DrawnEnergy: return "本次抽到的牌每有1点费用，获得1点能量";
    case Rule::TopCardBonus:
      return "若放回的是攻击牌，所有敌人本回合失去" + first + "点力量；若放回的是其他牌，获得1点能量";
    case Rule::BlockPerDiscard: return "本次每弃置1张牌，获得" + first + "点格挡";
    case Rule::LeftmostDamage: return "造成" + first + "点伤害。若打出前本牌在手牌最左侧，基础伤害变为3倍";
    case Rule::DrawPileDamage: return "造成等同于你当前抽牌堆张数的伤害";
    case Rule::DrawWithoutAttack: return "若手中没有攻击牌，抽" + first + "张牌";
    case Rule::DebuffDamage: return "造成" + first + "点伤害。目标每有1种减益，伤害增加" + second + "点";
    case Rule::EmptyHandBonus: return "若打出后手牌为空，抽" + first + "张牌并获得" + first + "点能量";
    case Rule::PriorPlays: return "造成等同于你本场战斗此前出牌张数的伤害";
  }
  return {};
}

}  // namespace

std::string StatusName(battle::StatusTypeId id) {
  const auto* status = FindStatus(id);
  return status ? status->name : "未知状态";
}

std::string DescribeStatus(battle::StatusTypeId id) {
  const auto* status = FindStatus(id);
  return status ? status->explanation : "未知状态";
}

std::string DescribeCardChoice(const battle::TargetRule& rule) {
  return PickText(rule, "牌");
}

std::string DescribeCardChoice(battle::CardDefinitionId id, bool upgraded, std::size_t choiceIndex,
                               const battle::TargetRule* live) {
  const auto* form = FindForm(id, upgraded);
  if (!form) return {};
  auto advanced = cards::AdvancedChoice(id, upgraded, choiceIndex);
  if (!advanced.empty() && !live) return advanced;
  for (std::size_t i = 0; i < form->effects.size(); ++i) {
    const auto* pile = PrimitiveAt<PileOperationSpec>(*form, i, TargetBinding::Actor);
    if (pile && pile->operation == PileOperation::SampleDraw) {
      if (choiceIndex == 0) {
        if (live && (live->domain != TargetDomain::OwnDraw || live->minCount != 1 || live->maxCount != 1)) return {};
        return advanced;
      }
      --choiceIndex;
      continue;
    }
    const auto* request = PrimitiveAt<RequestChoiceSpec>(*form, i, TargetBinding::Actor);
    if (!request) continue;
    if (choiceIndex == 0) {
      // 洗牌等触发可能插入一次其他牌区的请求，不应误用当前出牌的提示。
      const auto& rule = request->rule;
      if (live && (rule.domain != live->domain || rule.minCount != live->minCount ||
                   rule.maxCount < live->maxCount ||
                   (!advanced.empty() && rule.maxCount != live->maxCount))) return {};
      return advanced.empty() ? ChoiceText(*form, i, live) : advanced;
    }
    --choiceIndex;
  }
  return advanced;
}

std::string DescribeCard(battle::CardDefinitionId id, bool upgraded) {
  const auto* form = FindForm(id, upgraded);
  if (!form) {
    const auto* card = FindCardInfo(id);
    if (!card) return "未知卡牌";
    return card->playable ? "此牌没有升级形态" : "此牌尚未开放";
  }
  std::string text = cards::DescribeAdvanced(id, upgraded);
  if (!text.empty()) return text;
  if (form->innate) text += "固有。";
  if (form->retain) text += "保留。";
  if (form->ethereal) text += "虚无。";
  if (form->unplayable) text += "不可打出。";
  if (form->playCondition == PlayCondition::OwnDrawEmpty) text += "仅当你的抽牌堆为空时才能打出。";
  for (std::size_t i = 0; i < form->effects.size(); ++i) {
    const auto& effect = form->effects[i];
    std::string part;
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&effect)) {
      part = DescribePrimitive(*form, i, *primitive);
    } else {
      const auto& custom = std::get<CustomEffectSpec>(effect);
      // 劫掠用多步续抽实现同一条规则，不能在卡面上重复九遍。
      if (custom.rule == static_cast<ContentRuleId>(Rule::ContinueOnAttack) && i > 0) {
        const auto* previous = std::get_if<CustomEffectSpec>(&form->effects[i - 1]);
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
