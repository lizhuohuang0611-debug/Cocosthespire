#include "Mock/MockContent.h"

#include <algorithm>

namespace cocosthespire {
namespace mock {
namespace {

CardData MakeCard(const std::string& id, const std::string& name, const std::string& desc, int cost,
                  CardType type, TargetType target, int value, int value2, CardRarity rarity)
{
    CardData card;
    card.id = id;
    card.name = name;
    card.description = desc;
    card.cost = cost;
    card.type = type;
    card.target = target;
    card.value = value;
    card.value2 = value2;
    card.rarity = rarity;
    return card;
}

CardData Strike()
{
    return MakeCard("strike", "打击", "造成 6 点伤害。", 1, CardType::kAttack,
                    TargetType::kSingleEnemy, 6, 0, CardRarity::kBasic);
}

CardData Defend()
{
    return MakeCard("defend", "防御", "获得 5 点护盾。", 1, CardType::kSkill, TargetType::kSelf, 5,
                    0, CardRarity::kBasic);
}

CharacterData BuildIronclad()
{
    CharacterData data;
    data.id = CharacterId::kIronclad;
    data.name = "铁甲战士";
    data.title = "以血肉铸成壁垒";
    data.mechanic = "专属机制：力量与易伤。护盾在回合开始时清空，适合正面硬拼。";
    data.max_hp = 80;
    data.starting_relic = "燃烧之血";
    for (int i = 0; i < 5; ++i)
    {
        data.starting_deck.push_back(Strike());
    }
    for (int i = 0; i < 4; ++i)
    {
        data.starting_deck.push_back(Defend());
    }
    data.starting_deck.push_back(MakeCard("bash", "重击", "造成 8 点伤害，施加 2 层易伤。", 2,
                                          CardType::kAttack, TargetType::kSingleEnemy, 8, 2,
                                          CardRarity::kBasic));
    return data;
}

CharacterData BuildSilent()
{
    CharacterData data;
    data.id = CharacterId::kSilent;
    data.name = "静默猎手";
    data.title = "毒与影的舞者";
    data.mechanic = "专属机制：中毒。中毒在回合开始结算且无视护盾，适合慢慢磨死对手。";
    data.max_hp = 70;
    data.starting_relic = "蛇之戒指";
    for (int i = 0; i < 5; ++i)
    {
        data.starting_deck.push_back(Strike());
    }
    for (int i = 0; i < 5; ++i)
    {
        data.starting_deck.push_back(Defend());
    }
    for (int i = 0; i < 2; ++i)
    {
        data.starting_deck.push_back(MakeCard("survivor", "生存者", "获得 8 点护盾。", 1,
                                              CardType::kSkill, TargetType::kSelf, 8, 0,
                                              CardRarity::kBasic));
    }
    return data;
}

}  // namespace

const CharacterData& GetCharacter(CharacterId id)
{
    static const CharacterData ironclad = BuildIronclad();
    static const CharacterData silent = BuildSilent();
    return id == CharacterId::kSilent ? silent : ironclad;
}

std::vector<CharacterData> AllCharacters()
{
    return {GetCharacter(CharacterId::kIronclad), GetCharacter(CharacterId::kSilent)};
}

std::vector<CardData> BuildRewardChoices(CharacterId id, int count)
{
    std::vector<CardData> pool;
    pool.push_back(MakeCard("cleave", "顺劈斩", "对所有敌人造成 8 点伤害。", 1, CardType::kAttack,
                            TargetType::kAllEnemies, 8, 0, CardRarity::kCommon));
    pool.push_back(MakeCard("iron_wall", "铁壁", "获得 12 点护盾。", 1, CardType::kSkill,
                            TargetType::kSelf, 12, 0, CardRarity::kUncommon));
    pool.push_back(MakeCard("inflame", "燃烧", "获得 2 点力量。", 1, CardType::kPower,
                            TargetType::kSelf, 2, 0, CardRarity::kUncommon));
    pool.push_back(MakeCard("bash_plus", "重击+", "造成 10 点伤害，施加 3 层易伤。", 2,
                            CardType::kAttack, TargetType::kSingleEnemy, 10, 3, CardRarity::kRare));
    if (id == CharacterId::kSilent)
    {
        pool.push_back(MakeCard("poison_stab", "毒刃", "造成 4 点伤害，施加 3 层中毒。", 1,
                                CardType::kAttack, TargetType::kSingleEnemy, 4, 3,
                                CardRarity::kCommon));
        pool.push_back(MakeCard("dash", "疾跑", "获得 8 点护盾，抽 2 张牌。", 1, CardType::kSkill,
                                TargetType::kSelf, 8, 2, CardRarity::kUncommon));
    }
    else
    {
        pool.push_back(MakeCard("twin_strike", "双重打击", "造成 5 点伤害。", 1, CardType::kAttack,
                                TargetType::kSingleEnemy, 5, 0, CardRarity::kCommon));
        pool.push_back(MakeCard("shrug", "耸肩", "获得 8 点护盾，抽 1 张牌。", 1, CardType::kSkill,
                                TargetType::kSelf, 8, 1, CardRarity::kCommon));
    }

    std::vector<CardData> result;
    const int take = std::min<int>(count, static_cast<int>(pool.size()));
    for (int i = 0; i < take; ++i)
    {
        result.push_back(pool[static_cast<size_t>(i)]);
    }
    return result;
}

std::vector<EnemySpec> BuildEncounter(NodeType type)
{
    std::vector<EnemySpec> enemies;
    switch (type)
    {
        case NodeType::kElite:
            enemies.push_back({"哨卫", 58, 12, 8, 0, false});
            break;
        case NodeType::kBoss:
            enemies.push_back({"六角恶魔", 110, 14, 0, 2, true});
            break;
        default:
            enemies.push_back({"史莱姆", 30, 8, 0, 0, false});
            enemies.push_back({"强盗", 34, 10, 6, 0, false});
            break;
    }
    return enemies;
}

int RewardGold(NodeType type)
{
    switch (type)
    {
        case NodeType::kElite:
            return 45;
        case NodeType::kBoss:
            return 100;
        default:
            return 25;
    }
}

}  // namespace mock
}  // namespace cocosthespire
