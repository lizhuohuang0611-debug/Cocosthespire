/***************************************************************************
  文件名称：MockContent.cpp
  功    能：实现提供模拟战斗所需的卡牌和敌人数据。
  调用关系：MockBattleFacade 引用本文件的实现。
  说    明：对应 MockContent.h 的接口，文件内辅助逻辑服务于提供模拟战斗所需的卡牌和敌人数据。
 ***************************************************************************/
#include "Mock/MockContent.h"

#include <algorithm>

namespace cocosthespire {
namespace mock {
namespace {

/***************************************************************************
  函数名称：MakeCard
  功    能：计算卡牌数据中的构造牌。
  输入参数：id：待定位的字符串；name：标识对象的名称；desc：描述；cost：本次所需的费用；type：要处理的类别；
            target：效果作用的目标；value：待处理的值；value2：数值2；rarity：稀有度。
  返 回 值：供界面显示的卡牌数据。
  说    明：用于模拟实现中的提供模拟战斗所需的卡牌和敌人数据。
 ***************************************************************************/
CardData MakeCard(const std::string& id, const std::string& name,
                  const std::string& desc, int cost, CardType type,
                  TargetType target, int value, int value2, CardRarity rarity) {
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

/***************************************************************************
  函数名称：Strike
  功    能：构造模拟战斗的打击卡牌。
  输入参数：无。
  返 回 值：供界面显示的卡牌数据。
  说    明：处理过程中调用 MakeCard。
 ***************************************************************************/
CardData Strike() {
  return MakeCard("strike", "打击", "造成 6 点伤害。", 1, CardType::kAttack,
                  TargetType::kSingleEnemy, 6, 0, CardRarity::kBasic);
}

/***************************************************************************
  函数名称：Defend
  功    能：构造模拟战斗的防御卡牌。
  输入参数：无。
  返 回 值：供界面显示的卡牌数据。
  说    明：处理过程中调用 MakeCard。
 ***************************************************************************/
CardData Defend() {
  return MakeCard("defend", "防御", "获得 5 点护盾。", 1, CardType::kSkill,
                  TargetType::kSelf, 5, 0, CardRarity::kBasic);
}

/***************************************************************************
  函数名称：BuildIronclad
  功    能：计算角色信息中的构造战士。
  输入参数：无。
  返 回 值：角色信息。
  说    明：处理过程中调用 Strike、Defend、MakeCard。
 ***************************************************************************/
CharacterData BuildIronclad() {
  CharacterData data;
  data.id = CharacterId::kIronclad;
  data.name = "铁甲战士";
  data.title = "以血肉铸成壁垒";
  data.mechanic = "专属机制：力量与易伤。护盾在回合开始时清空，适合正面硬拼。";
  data.max_hp = 80;
  data.starting_relic = "燃烧之血";
  for (int i = 0; i < 5; ++i) {
    data.starting_deck.push_back(Strike());
  }
  for (int i = 0; i < 4; ++i) {
    data.starting_deck.push_back(Defend());
  }
  data.starting_deck.push_back(MakeCard(
      "bash", "重击", "造成 8 点伤害，施加 2 层易伤。", 2, CardType::kAttack,
      TargetType::kSingleEnemy, 8, 2, CardRarity::kBasic));
  return data;
}

/***************************************************************************
  函数名称：BuildSilent
  功    能：计算角色信息中的构造猎手。
  输入参数：无。
  返 回 值：角色信息。
  说    明：处理过程中调用 Strike、Defend、MakeCard。
 ***************************************************************************/
CharacterData BuildSilent() {
  CharacterData data;
  data.id = CharacterId::kSilent;
  data.name = "静默猎手";
  data.title = "毒与影的舞者";
  data.mechanic =
      "专属机制：中毒。中毒在回合开始结算且无视护盾，适合慢慢磨死对手。";
  data.max_hp = 70;
  data.starting_relic = "蛇之戒指";
  for (int i = 0; i < 5; ++i) {
    data.starting_deck.push_back(Strike());
  }
  for (int i = 0; i < 5; ++i) {
    data.starting_deck.push_back(Defend());
  }
  for (int i = 0; i < 2; ++i) {
    data.starting_deck.push_back(
        MakeCard("survivor", "生存者", "获得 8 点护盾。", 1, CardType::kSkill,
                 TargetType::kSelf, 8, 0, CardRarity::kBasic));
  }
  return data;
}

}  // namespace

/***************************************************************************
  函数名称：GetCharacter
  功    能：计算角色信息中的读取角色。
  输入参数：id：待定位的角色编号。
  返 回 值：角色信息的引用。
  说    明：处理过程中调用 BuildIronclad、BuildSilent。
 ***************************************************************************/
const CharacterData& GetCharacter(CharacterId id) {
  static const CharacterData ironclad = BuildIronclad();
  static const CharacterData silent = BuildSilent();
  return id == CharacterId::kSilent ? silent : ironclad;
}

/***************************************************************************
  函数名称：AllCharacters
  功    能：取得全部角色。
  输入参数：无。
  返 回 值：角色信息列表。
  说    明：处理过程中调用 GetCharacter。
 ***************************************************************************/
std::vector<CharacterData> AllCharacters() {
  return {GetCharacter(CharacterId::kIronclad),
          GetCharacter(CharacterId::kSilent)};
}

/***************************************************************************
  函数名称：BuildRewardChoices
  功    能：构造奖励选择。
  输入参数：id：待定位的角色编号；count：本次处理的数量。
  返 回 值：卡牌数据列表。
  说    明：处理过程中调用 MakeCard。
 ***************************************************************************/
std::vector<CardData> BuildRewardChoices(CharacterId id, int count) {
  std::vector<CardData> pool;
  pool.push_back(MakeCard("cleave", "顺劈斩", "对所有敌人造成 8 点伤害。", 1,
                          CardType::kAttack, TargetType::kAllEnemies, 8, 0,
                          CardRarity::kCommon));
  pool.push_back(MakeCard("iron_wall", "铁壁", "获得 12 点护盾。", 1,
                          CardType::kSkill, TargetType::kSelf, 12, 0,
                          CardRarity::kUncommon));
  pool.push_back(MakeCard("inflame", "燃烧", "获得 2 点力量。", 1,
                          CardType::kPower, TargetType::kSelf, 2, 0,
                          CardRarity::kUncommon));
  pool.push_back(MakeCard(
      "bash_plus", "重击+", "造成 10 点伤害，施加 3 层易伤。", 2,
      CardType::kAttack, TargetType::kSingleEnemy, 10, 3, CardRarity::kRare));
  if (id == CharacterId::kSilent) {
    pool.push_back(MakeCard("poison_stab", "毒刃",
                            "造成 4 点伤害，施加 3 层中毒。", 1,
                            CardType::kAttack, TargetType::kSingleEnemy, 4, 3,
                            CardRarity::kCommon));
    pool.push_back(MakeCard("dash", "疾跑", "获得 8 点护盾，抽 2 张牌。", 1,
                            CardType::kSkill, TargetType::kSelf, 8, 2,
                            CardRarity::kUncommon));
  } else {
    pool.push_back(MakeCard("twin_strike", "双重打击", "造成 5 点伤害。", 1,
                            CardType::kAttack, TargetType::kSingleEnemy, 5, 0,
                            CardRarity::kCommon));
    pool.push_back(MakeCard("shrug", "耸肩", "获得 8 点护盾，抽 1 张牌。", 1,
                            CardType::kSkill, TargetType::kSelf, 8, 1,
                            CardRarity::kCommon));
  }

  std::vector<CardData> result;
  const int take = std::min<int>(count, static_cast<int>(pool.size()));
  for (int i = 0; i < take; ++i) {
    result.push_back(pool[static_cast<size_t>(i)]);
  }
  return result;
}

/***************************************************************************
  函数名称：BuildEncounter
  功    能：计算敌人规格列表中的构造遭遇。
  输入参数：type：房间类型。
  返 回 值：敌人规格列表。
  说    明：用于模拟实现中的提供模拟战斗所需的卡牌和敌人数据。
 ***************************************************************************/
std::vector<EnemySpec> BuildEncounter(NodeType type) {
  std::vector<EnemySpec> enemies;
  switch (type) {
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

/***************************************************************************
  函数名称：RewardGold
  功    能：取得奖励金币。
  输入参数：type：房间类型。
  返 回 值：奖励金币。
  说    明：用于模拟实现中的提供模拟战斗所需的卡牌和敌人数据。
 ***************************************************************************/
int RewardGold(NodeType type) {
  switch (type) {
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
