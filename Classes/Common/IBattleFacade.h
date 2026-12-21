// 战斗端口：界面与规则层之间唯一的接口
#ifndef COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_
#define COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_

#include <cstdint>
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
    kConditionNotMet
};

struct PlayResult
{
    PlayCardError error = PlayCardError::kOk;
    std::string message;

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

    virtual PlayResult EndTurn() = 0;

    /// 回应核心发来的中途选择：选牌（手牌/牌堆实例）或选择目标实体。
    virtual PlayResult ChooseCards(const std::vector<int>& card_instance_ids) = 0;
    virtual PlayResult ChooseTargets(const std::vector<int>& entity_ids) = 0;

    /// 战斗内使用一瓶已持有的药水。potion_id 为内容层 PotionId 数值。
    virtual PlayResult UsePotion(int potion_id, int target_enemy_id)
    {
        (void)potion_id;
        (void)target_enemy_id;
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

    virtual void Poll() {}
    virtual std::uint64_t Revision() const
    {
        return 0;
    }
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_I_BATTLE_FACADE_H_
