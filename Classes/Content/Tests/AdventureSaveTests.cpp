#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"

namespace {

using namespace cts::battle;
using namespace cts::content;

void Check(bool ok, const char* message)
{
    if (!ok)
    {
        throw std::runtime_error(message);
    }
}

} // namespace

int main()
{
    try
    {
        constexpr PlayerId player{1};
        const AdventureSeat seat{player, kIroncladCharacter, std::nullopt};
        const auto map = GenerateStageMap(1, 236);
        Check(map.has_value(), "地图生成失败");
        AdventureRun run({seat}, *map, 236);
        Check(run.Enter(0).has_value(), "进入首个节点失败");
        const auto checkpoint = run.Checkpoint();
        Check(checkpoint.has_value(), "进入节点后应可取得检查点");
        const std::string encoded = EncodeAdventure(*checkpoint);
        const auto decoded = DecodeAdventure(encoded);
        Check(decoded.has_value(), "检查点解码失败");
        AdventureRun loaded(*decoded);
        const auto again = loaded.Checkpoint();
        Check(again.has_value(), "读档后无法取得检查点");
        Check(EncodeAdventure(*again) == encoded, "检查点往返编码不一致");
        const auto& before = run.Resources().Players().front();
        const auto& after = loaded.Resources().Players().front();
        Check(before.hp == after.hp && before.maxHp == after.maxHp &&
                  before.gold == after.gold && before.deck.size() == after.deck.size(),
              "读档后玩家资源不一致");
        Check(run.Resources().Assets(player)->relics ==
                  loaded.Resources().Assets(player)->relics,
              "读档后遗物不一致");
        Check(run.Rooms().Rooms().Current() == loaded.Rooms().Rooms().Current(),
              "读档后当前节点不一致");
        Check(run.Rooms().Rooms().Map().stage == loaded.Rooms().Rooms().Map().stage,
              "读档后阶段不一致");

        const auto room = loaded.Rooms().Rooms().Visited(0);
        if (room && (room->type == RoomType::Monster || room->type == RoomType::Elite))
        {
            const auto start = loaded.StartBattle(BattleId{1}, 123);
            Check(!start.error && !start.update.stopped && start.update.frame,
                  "读档后无法开始战斗");
            Check(loaded.Cancel(BattleId{1}), "读档后无法取消战斗");
        }
        std::cout << "[PASS] 冒险检查点往返编码、资源与战斗入口" << std::endl;
    }
    catch (const std::exception& error)
    {
        std::cerr << "[FAIL] " << error.what() << std::endl;
        return 1;
    }
    return 0;
}
