#pragma once

// 遗物展示文本：优先读取 B 的正式遗物目录，旧占位名称保留为兜底。

#include <string>
#include <string_view>
#include <unordered_map>

#include "Common/BattleApi.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicRegistry.h"

namespace cocosthespire {

inline std::string RelicName(battle::RelicDefinitionId id)
{
    if (const auto* record = cts::content::LookupRelic(id))
    {
        return std::string(record->name);
    }
    return "遗物";
}

inline std::string RelicDescription(const std::string& name)
{
    // 先按正式遗物目录查找，确保新增遗物不需要在界面层重复维护文本。
    const cts::content::RelicRecord* record = nullptr;
    for (const auto& item : cts::content::AllRelics())
    {
        if (item.name == name)
        {
            record = &item;
            break;
        }
    }
    if (record != nullptr)
    {
        if (const auto* info = cts::content::FindRelicInfo(record->id))
        {
            return std::string(info->effect);
        }
        for (const auto& pool : cts::content::AncientPools())
        {
            for (const auto& item : pool)
            {
                if (item.id == record->id)
                {
                    return std::string(item.effect);
                }
            }
        }
        if (const auto* event = cts::content::FindEventRelic(record->id))
        {
            return std::string("事件遗物：") + std::string(event->name);
        }
        if (const auto* boss = cts::content::FindBossRelicInfo(record->id))
        {
            return std::string("首领遗物：") + std::string(boss->name);
        }
    }

    // 兜底：保留旧版界面已经写好的初始/先古遗物说明。
    static const std::unordered_map<std::string, std::string> descriptions = {
        {"燃烧之血", "战斗结束时恢复 6 点生命。"},
        {"蛇之戒指", "战斗开始时额外抽 2 张牌。"},
        {"心眼", "一回合内未受到攻击伤害，下回合额外抽 1 张牌。"},
        {"旧书页", "获得 2 次罕见角色牌奖励（三选一）。"},
        {"遗物匣", "从当前角色遗物池中抽取 1 件常规遗物。"},
        {"无字书", "从无色牌中三选一，加入永久牌组。"},
        {"金色书页", "获得 1 张随机稀有角色牌。"},
        {"精装手册", "获得 2 次升级版普通角色牌奖励。"},
        {"复写纸", "复制完整初始牌组；最大与当前生命 +30。"},
        {"磨损的剑柄", "获得无色牌【究极打击】。"},
        {"磨损的盾牌", "获得无色牌【究极防御】。"},
        {"橡皮擦", "删除 1 张初始牌。"},
        {"染色剂", "变化 1 张初始牌。"},
        {"剪刀", "删除 2 张不同的初始牌；失去 15 最大生命。"},
        {"试剂瓶", "选择 2 张不同的初始牌分别变化；失去 15 当前生命。"},
        {"修订稿", "删除 1 张、变化 1 张初始牌；失去 5 最大生命。"},
        {"磨刀石", "升级 1 张初始牌。"},
        {"双面砥石", "升级 2 张不同的初始牌；失去 20 当前生命。"},
        {"基础训练手册", "删除独特初始牌，升级全部打击与防御；失去 30 当前生命。"},
        {"钱袋", "立即获得 150 金币。"},
        {"悬赏令", "每次击败精英额外获得 50 金币。"},
        {"备用钥匙", "宝箱展示 2 件遗物，至多选择 1 件。"},
        {"补给箱", "获得 1 瓶罕见药水；宝箱额外 +35 金币。"},
        {"会员卡", "商店删牌价格由 75 金币降为 25 金币。"},
        {"批注本", "跳过卡牌奖励后，下次奖励全部为升级牌。"},
        {"余温石", "每次在火堆休息时，最大生命 +7。"},
        {"随身药箱", "药水栏位 +1；进入每张常规地图获得 1 瓶普通药水。"},
    };
    const auto it = descriptions.find(name);
    return it == descriptions.end() ? std::string() : it->second;
}

} // namespace cocosthespire
