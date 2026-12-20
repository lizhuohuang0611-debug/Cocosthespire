#include "Common/CardText.h"

#include <cstdint>
#include <string>
#include <vector>

#include "Content/Cards/Definitions.h"
#include "Core/Contracts/StatusIds.h"

namespace cocosthespire {
namespace {

using battle::ApplyStatusSpec;
using battle::CustomEffectSpec;
using battle::DirectDamageSpec;
using battle::DrawCardsSpec;
using battle::EffectSpec;
using battle::GainBlockSpec;
using battle::GainEnergySpec;
using battle::HealSpec;
using battle::MoveChosenCardsSpec;
using battle::PayHpSpec;
using battle::PrimitiveEffect;
using battle::PrimitiveEffectSpec;
using battle::RemoveStatusSpec;
using battle::RequestChoiceSpec;
using battle::TargetBinding;
using battle::TargetDomain;
using battle::AdjustNormalDrawSpec;
using battle::DealDamageSpec;

std::string StatusName(battle::StatusTypeId id)
{
    switch (static_cast<std::uint32_t>(id))
    {
        case 1:
            return "中毒";
        case 2:
            return "力量";
        case 3:
            return "虚弱";
        case 4:
            return "易伤";
        case 5:
            return "敏捷";
        case 6:
            return "脆弱";
        case 7:
            return "人工制品";
        case 8:
            return "临时力量";
        case 9:
            return "专注";
        case 10:
            return "撕裂";
        case 11:
            return "临时敏捷";
        default:
            return "状态";
    }
}

std::string MoveVerb(battle::CardZone zone)
{
    switch (zone)
    {
        case battle::CardZone::Discard:
            return "弃置";
        case battle::CardZone::Exhaust:
            return "消耗";
        case battle::CardZone::Draw:
            return "置于抽牌堆顶";
        case battle::CardZone::Hand:
            return "加入手牌";
        default:
            return "移动";
    }
}

std::string ChoiceSource(TargetDomain domain)
{
    switch (domain)
    {
        case TargetDomain::OwnHand:
            return "手牌";
        case TargetDomain::OwnDiscard:
            return "弃牌堆";
        case TargetDomain::OwnExhaust:
            return "消耗堆";
        case TargetDomain::OwnDraw:
            return "抽牌堆";
        default:
            return "牌";
    }
}

std::string ChoiceCount(std::uint8_t min_count, std::uint8_t max_count)
{
    if (min_count == 0 && max_count > 0)
    {
        return "至多 " + std::to_string(max_count) + " 张";
    }
    if (min_count == max_count)
    {
        return std::to_string(min_count) + " 张";
    }
    return std::to_string(min_count) + "～" + std::to_string(max_count) + " 张";
}

std::string DescribeRequestChoice(const RequestChoiceSpec& request)
{
    const auto& rule = request.rule;
    const std::string count = ChoiceCount(rule.minCount, rule.maxCount);
    const std::string source = ChoiceSource(rule.domain);
    if (source == "手牌")
    {
        return "选择 " + count + "手牌";
    }
    if (source == "牌")
    {
        return "选择 " + count + "牌";
    }
    return "从" + source + "选择 " + count + "牌";
}

std::string DescribePrimitive(const PrimitiveEffectSpec& spec)
{
    if (const auto* damage = std::get_if<DealDamageSpec>(&spec.effect))
    {
        switch (spec.targets)
        {
            case TargetBinding::AllLivingEnemies:
                return "对所有敌人造成 " + std::to_string(damage->amount) + " 点伤害";
            case TargetBinding::OtherLivingEnemies:
                return "对其他敌人造成 " + std::to_string(damage->amount) + " 点伤害";
            case TargetBinding::RandomLivingEnemy:
                return "对随机敌人造成 " + std::to_string(damage->amount) + " 点伤害";
            case TargetBinding::Actor:
                return "对自己造成 " + std::to_string(damage->amount) + " 点伤害";
            case TargetBinding::CommandPlayer:
                return "对目标玩家造成 " + std::to_string(damage->amount) + " 点伤害";
            case TargetBinding::IntentTargets:
                return "对目标造成 " + std::to_string(damage->amount) + " 点伤害";
            default:
                return "造成 " + std::to_string(damage->amount) + " 点伤害";
        }
    }
    if (const auto* direct = std::get_if<DirectDamageSpec>(&spec.effect))
    {
        return "造成 " + std::to_string(direct->amount) + " 点直接伤害";
    }
    if (const auto* block = std::get_if<GainBlockSpec>(&spec.effect))
    {
        switch (spec.targets)
        {
            case TargetBinding::CommandPlayer:
                return "使目标玩家获得 " + std::to_string(block->amount) + " 点格挡";
            case TargetBinding::AllLivingPlayers:
                return "所有玩家获得 " + std::to_string(block->amount) + " 点格挡";
            default:
                return "获得 " + std::to_string(block->amount) + " 点格挡";
        }
    }
    if (const auto* draw = std::get_if<DrawCardsSpec>(&spec.effect))
    {
        return "抽 " + std::to_string(draw->count) + " 张牌";
    }
    if (const auto* energy = std::get_if<GainEnergySpec>(&spec.effect))
    {
        return "获得 " + std::to_string(energy->amount) + " 点能量";
    }
    if (const auto* heal = std::get_if<HealSpec>(&spec.effect))
    {
        return "恢复 " + std::to_string(heal->amount) + " 点生命";
    }
    if (const auto* pay = std::get_if<PayHpSpec>(&spec.effect))
    {
        return "失去 " + std::to_string(pay->amount) + " 点生命";
    }
    if (const auto* status = std::get_if<ApplyStatusSpec>(&spec.effect))
    {
        const int stacks = status->stacks;
        const int amount = stacks < 0 ? -stacks : stacks;
        const std::string name = StatusName(status->status);
        const bool negative = stacks < 0;
        switch (spec.targets)
        {
            case TargetBinding::Actor:
                return std::string(negative ? "失去 " : "获得 ") + std::to_string(amount) +
                       " 层" + name;
            case TargetBinding::AllLivingEnemies:
                return std::string(negative ? "使所有敌人减少 " : "对所有敌人施加 ") +
                       std::to_string(amount) + " 层" + name;
            case TargetBinding::OtherLivingEnemies:
                return std::string(negative ? "使其他敌人减少 " : "对其他敌人施加 ") +
                       std::to_string(amount) + " 层" + name;
            case TargetBinding::CommandPlayer:
                return std::string(negative ? "使目标玩家减少 " : "使目标玩家获得 ") +
                       std::to_string(amount) + " 层" + name;
            case TargetBinding::AllLivingPlayers:
                return std::string(negative ? "所有玩家减少 " : "所有玩家获得 ") +
                       std::to_string(amount) + " 层" + name;
            default:
                return std::string(negative ? "使目标减少 " : "施加 ") + std::to_string(amount) +
                       " 层" + name;
        }
    }
    if (const auto* remove = std::get_if<RemoveStatusSpec>(&spec.effect))
    {
        const std::string name = StatusName(remove->status);
        if (remove->count.has_value())
        {
            return "移除 " + std::to_string(*remove->count) + " 层" + name;
        }
        return "移除全部" + name;
    }
    if (const auto* request = std::get_if<RequestChoiceSpec>(&spec.effect))
    {
        return DescribeRequestChoice(*request);
    }
    if (const auto* move = std::get_if<MoveChosenCardsSpec>(&spec.effect))
    {
        return "将所选牌" + MoveVerb(move->destination);
    }
    if (const auto* adjust = std::get_if<AdjustNormalDrawSpec>(&spec.effect))
    {
        if (adjust->delta > 0)
        {
            return "下回合正常抽牌 +" + std::to_string(adjust->delta);
        }
        if (adjust->delta < 0)
        {
            return "下回合正常抽牌 " + std::to_string(adjust->delta);
        }
        return "下回合正常抽牌不变";
    }
    return "特殊效果";
}

int Arg(const std::vector<std::int32_t>& args, std::size_t index)
{
    return index < args.size() ? args[index] : 0;
}

bool IsRule(const EffectSpec& spec, cts::content::cards::Rule rule)
{
    if (const auto* custom = std::get_if<CustomEffectSpec>(&spec))
    {
        return static_cast<std::uint32_t>(custom->rule) == static_cast<std::uint32_t>(rule);
    }
    return false;
}

std::string DescribeCustom(const CustomEffectSpec& spec)
{
    using cts::content::cards::Rule;
    const auto rule = static_cast<Rule>(static_cast<std::uint32_t>(spec.rule));
    const auto& args = spec.arguments;
    switch (rule)
    {
        case Rule::BlockDamage:
            return "造成等同于当前格挡的伤害";
        case Rule::DoubleVulnerable:
            return "使目标已有的易伤层数翻倍";
        case Rule::VulnerableDamage:
            return "造成 " + std::to_string(Arg(args, 0)) + " 点伤害，目标每有 1 层易伤再增加 " +
                   std::to_string(Arg(args, 1)) + " 点";
        case Rule::ExtraHitIfVulnerable:
            return "若目标有易伤，再造成 " + std::to_string(Arg(args, 0)) + " 点伤害";
        case Rule::StrengthBlock:
            return "获得 " + std::to_string(Arg(args, 0)) + " 点格挡，每有 1 点力量额外增加 " +
                   std::to_string(Arg(args, 1)) + " 点";
        case Rule::VulnerableStrength:
            return "若目标有易伤，获得等同于其易伤层数的力量";
        case Rule::ContinueOnAttack:
            return "若本次抽到的牌是攻击牌，再抽 1 张牌";
        case Rule::ExhaustDamage:
            return "造成 " + std::to_string(Arg(args, 0)) +
                   " 点伤害，本场每消耗过 1 张牌再增加 " + std::to_string(Arg(args, 1)) + " 点";
        case Rule::ExhaustThreshold:
            return "若本场已消耗至少 " + std::to_string(Arg(args, 0)) +
                   " 张牌，对所有敌人造成 " + std::to_string(Arg(args, 1)) + " 点伤害";
        case Rule::AllyBlock:
            return "使队友获得等同于你当前格挡的格挡";
        case Rule::PoisonIfPoisoned:
            return "若目标已有中毒，再施加 " + std::to_string(Arg(args, 0)) + " 层中毒";
        case Rule::HitsPerSkill:
            return "手牌中每有 1 张技能牌，造成 " + std::to_string(Arg(args, 0)) + " 点伤害";
        case Rule::HandPenalty:
            return "造成 " + std::to_string(Arg(args, 0)) +
                   " 点伤害，手牌中每有 1 张牌减少 " + std::to_string(Arg(args, 1)) + " 点";
        case Rule::BlockOnDrawnSkill:
            return "若抽到的牌是技能牌，获得 " + std::to_string(Arg(args, 0)) + " 点格挡";
        case Rule::EnemyPoisonBlock:
            return "获得等同于所有敌人中毒层数之和的格挡";
        case Rule::FocusBlock:
            return "获得等同于专注层数的格挡";
        case Rule::HitWithoutFocus:
            return "若没有专注，造成 " + std::to_string(Arg(args, 0)) + " 点伤害";
        case Rule::FocusPenalty:
            return "获得 " + std::to_string(Arg(args, 0)) + " 点格挡，每有 1 层专注减少 1 点";
        case Rule::FocusOnKill:
            return "若击杀目标，获得 " + std::to_string(Arg(args, 0)) + " 层专注";
        case Rule::DrawOnRend:
            return "若目标有撕裂，抽 " + std::to_string(Arg(args, 0)) + " 张牌";
        case Rule::GainWithoutFocus:
            return "若没有专注，获得 " + std::to_string(Arg(args, 0)) + " 层专注";
        case Rule::SpendFocus:
            return "消耗至多 " + std::to_string(Arg(args, 0)) + " 层专注，每消耗 1 层获得 " +
                   std::to_string(Arg(args, 1)) + " 点格挡";
        case Rule::ConvertFocus:
            return "消耗全部专注，每层转化为 1 点力量";
        case Rule::DrawnEnergy:
            return "获得等同于本次抽到牌费用之和的能量";
        case Rule::DrawWithoutAttack:
            return "若手牌中没有攻击牌，抽 " + std::to_string(Arg(args, 0)) + " 张牌";
        case Rule::DebuffDamage:
            return "造成 " + std::to_string(Arg(args, 0)) +
                   " 点伤害，目标每有一种负面状态再增加 " + std::to_string(Arg(args, 1)) + " 点";
        case Rule::EmptyHandBonus:
            return "若手牌为空，抽 " + std::to_string(Arg(args, 0)) + " 张牌并获得 " +
                   std::to_string(Arg(args, 0)) + " 点能量";
        case Rule::PriorPlays:
            return "造成等同于本场此前已打出牌数的伤害";
    }
    return "特殊效果";
}

struct Part
{
    std::string text;
    int count = 1;
};

void AppendPart(std::vector<Part>& parts, const std::string& text)
{
    if (text.empty())
    {
        return;
    }
    if (!parts.empty() && parts.back().text == text)
    {
        ++parts.back().count;
        return;
    }
    parts.push_back({text, 1});
}

std::string DescribeFormInternal(const battle::CardForm& form)
{
    std::vector<Part> parts;
    for (std::size_t i = 0; i < form.effects.size(); ++i)
    {
        const auto& spec = form.effects[i];
        if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec))
        {
            if (const auto* request = std::get_if<RequestChoiceSpec>(&primitive->effect))
            {
                if (i + 1 < form.effects.size())
                {
                    if (const auto* next = std::get_if<PrimitiveEffectSpec>(&form.effects[i + 1]))
                    {
                        if (const auto* move = std::get_if<MoveChosenCardsSpec>(&next->effect))
                        {
                            AppendPart(parts,
                                       DescribeRequestChoice(*request) + "并" +
                                           MoveVerb(move->destination));
                            ++i;
                            continue;
                        }
                    }
                }
            }
            AppendPart(parts, DescribePrimitive(*primitive));
            continue;
        }
        if (const auto* custom = std::get_if<CustomEffectSpec>(&spec))
        {
            if (static_cast<std::uint32_t>(custom->rule) ==
                static_cast<std::uint32_t>(cts::content::cards::Rule::ContinueOnAttack))
            {
                int count = 1;
                while (i + 1 < form.effects.size() &&
                       IsRule(form.effects[i + 1], cts::content::cards::Rule::ContinueOnAttack))
                {
                    ++count;
                    ++i;
                }
                AppendPart(parts, "若本次抽到的牌是攻击牌，再抽 1 张牌（最多再触发 " +
                                      std::to_string(count) + " 次）");
                continue;
            }
            AppendPart(parts, DescribeCustom(*custom));
        }
    }
    if (form.exhaustOnPlay)
    {
        AppendPart(parts, "消耗");
    }
    if (form.retain)
    {
        AppendPart(parts, "保留");
    }
    if (parts.empty())
    {
        return "无效果";
    }
    std::string text;
    for (const auto& part : parts)
    {
        if (!text.empty())
        {
            text += "；";
        }
        text += part.text;
        if (part.count > 1)
        {
            text += " ×" + std::to_string(part.count);
        }
    }
    return text;
}

} // namespace

std::string DescribeCard(const cts::content::CardInfo& info, bool upgraded)
{
    if (!info.playable.has_value())
    {
        return "（此形态暂未接入战斗）";
    }
    const battle::CardForm& form =
        upgraded && info.playable->upgraded.has_value() ? *info.playable->upgraded
                                                       : info.playable->base;
    return DescribeFormInternal(form);
}

std::string DescribeCardForm(const battle::CardForm& form)
{
    return DescribeFormInternal(form);
}

std::string StatusDisplayName(battle::StatusTypeId id)
{
    return StatusName(id);
}

} // namespace cocosthespire
