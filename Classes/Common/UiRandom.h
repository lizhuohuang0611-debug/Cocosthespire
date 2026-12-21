#pragma once

// 界面层随机源：只用于先古遗物、卡牌奖励品质等展示层随机，
// 不参与战斗规则判定。固定种子保证同一局可重复。

#include <cstdint>
#include <random>
#include <sstream>
#include <string>

#include "Common/BattleApi.h"

namespace cocosthespire {

class UiRandom final : public battle::DecisionRandom
{
public:
    explicit UiRandom(std::uint64_t seed) : engine_(seed) {}

    std::uint32_t uniformIndex(std::uint32_t count) override
    {
        if (count == 0)
        {
            return 0;
        }
        std::uniform_int_distribution<std::uint32_t> distribution(0, count - 1);
        return distribution(engine_);
    }

    /// 存档用：保存/恢复随机引擎的完整状态，读档后奖励品质序列保持一致。
    std::string SaveState() const
    {
        std::ostringstream stream;
        stream << engine_;
        return stream.str();
    }

    bool LoadState(const std::string& state)
    {
        std::istringstream stream(state);
        stream >> engine_;
        return !stream.fail();
    }

private:
    std::mt19937_64 engine_;
};

} // namespace cocosthespire
