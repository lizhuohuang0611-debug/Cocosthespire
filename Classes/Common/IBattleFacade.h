// 战斗端口：界面与规则层之间唯一的接口
#ifndef COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_
#define COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Common/BattleViewState.h"

namespace cocosthespire {

enum class PlayCardError
{
    kOk,
    kNotPlayerTurn,
    kNotEnoughEnergy,
    kInvalidTarget,
    kTargetDead,
    kCardNotInHand,
    kBattleOver,
    kWaitingForChoice,
    kConditionNotMet
};

struct PlayResult
{
    PlayCardError error = PlayCardError::kOk;
    std::string message;
    std::optional<std::uint64_t> wait_for_choice_after;

    bool ok() const
    {
        return error == PlayCardError::kOk;
    }

    static PlayResult Ok()
    {
        return PlayResult{};
    }

    static PlayResult Fail(PlayCardError error, const std::string& message)
    {
        PlayResult result;
        result.error = error;
        result.message = message;
        return result;
    }
};

class IBattleFacade
{
public:
    virtual ~IBattleFacade() = default;

    virtual const BattleViewState& GetState() const = 0;

    /// 出牌。失败时状态必须保持不变（不扣能量、不弃牌、不触发遗物）。
    virtual PlayResult PlayCard(int hand_index, int target_enemy_id) = 0;

    // 只读卡面预览，不计算目标格挡，也不提交出牌。
    virtual std::optional<int> PreviewAttackDamage(int card_instance_id, int enemy_id) const
    {
        (void)card_instance_id;
        (void)enemy_id;
        return std::nullopt;
    }

    virtual PlayResult EndTurn() = 0;

    /// 回应核心发来的中途选择：选牌（手牌/牌堆实例）或选择目标实体。
    virtual PlayResult ChooseCards(const std::vector<int>& card_instance_ids) = 0;
    virtual PlayResult ChooseTargets(const std::vector<int>& entity_ids) = 0;

    /// 指定当前栏位及其药水定义，防止快照更新后误用其他药水。
    /// target_id 为界面实体（0 自身，-1 起依次为队友，正数为敌人），空表示无显式目标。
    virtual PlayResult UsePotion(std::size_t slot, int potion_id, std::optional<int> target_id)
    {
        (void)slot;
        (void)potion_id;
        (void)target_id;
        return PlayResult::Fail(PlayCardError::kBattleOver, "当前战斗不支持使用药水");
    }

    virtual std::vector<BattleEvent> ConsumeEvents() = 0;

    /// 查看隐藏牌堆内容（按定义排序，不暴露真实顺序）。
    virtual std::vector<CardViewData> GetPileCards(PileKind pile) const
    {
        (void)pile;
        return {};
    }

    virtual bool IsOver() const = 0;

    // Play and EndTurn are confirmed by the matching receipt and its authoritative snapshot.
    virtual bool CombatActionPending() const { return false; }
    virtual std::optional<PlayResult> ConsumeCombatActionFailure() { return std::nullopt; }
    virtual void Poll() {}
    virtual std::uint64_t Revision() const
    {
        return 0;
    }
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_
