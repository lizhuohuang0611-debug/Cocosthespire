// 原型期内容表（B 的 CardLibrary / EnemyLibrary 完成后替换）
#ifndef COCOSTHESPIRE_MOCK_MOCK_CONTENT_H_
#define COCOSTHESPIRE_MOCK_MOCK_CONTENT_H_

#include <string>
#include <vector>

#include "Common/GameTypes.h"

namespace cocosthespire {
namespace mock {

struct EnemySpec
{
    std::string name;
    int max_hp = 30;
    int attack = 8;
    int defend = 0;
    int buff = 0;
    bool boss = false;
};

const CharacterData& GetCharacter(CharacterId id);
std::vector<CharacterData> AllCharacters();
std::vector<CardData> BuildRewardChoices(CharacterId id, int count);
std::vector<EnemySpec> BuildEncounter(NodeType type);
int RewardGold(NodeType type);

}  // namespace mock
}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_MOCK_MOCK_CONTENT_H_
