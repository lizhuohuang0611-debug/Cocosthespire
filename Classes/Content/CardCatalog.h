/***************************************************************************
  文件名称：CardCatalog.h
  功    能：声明用于登记卡牌目录、可执行定义及角色初始牌组的接口和数据类型。
  调用关系：卡牌登记函数提供定义，CardRegistry 向战斗核心提供可执行形态。
  说    明：目录保留设计条目，发牌前还需检查具体形态是否可用。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 高 16 位分池，低 16 位为稳定局部编号。无色 C004 的局部编号为 4，空号不复用。
/***************************************************************************
  类型名称：CardPool
  功    能：区分三名角色、无色牌、特殊牌和事件牌的定义池。
  说    明：编码时占据卡牌定义编号的高 16 位。
 ***************************************************************************/
enum class CardPool : std::uint16_t {
  Ironclad = 1,
  Silent = 2,
  Ronin = 3,
  Colorless = 4,
  Special = 5,
  Event = 6
};
/***************************************************************************
  类型名称：CardKind
  功    能：区分攻击、技能、能力、状态和诅咒。
  说    明：用于目录分类及牌面展示。
 ***************************************************************************/
enum class CardKind { Attack, Skill, Power, Status, Curse };
/***************************************************************************
  类型名称：Rarity
  功    能：区分基础、普通、罕见、稀有、先古和特殊品质。
  说    明：用于筛选候选和显示品质。
 ***************************************************************************/
enum class Rarity { Basic, Common, Uncommon, Rare, Ancient, Special };

/***************************************************************************
  函数名称：CardId
  功    能：将卡池和池内编号组合为卡牌定义编号。
  输入参数：pool：可选条目的候选池；number：池内编号。
  返 回 值：高 16 位为卡池、低 16 位为局部编号的强类型 ID。
  说    明：同池内不复用已留空的编号。
 ***************************************************************************/
constexpr battle::CardDefinitionId CardId(CardPool pool, std::uint16_t number) {
  return battle::CardDefinitionId{(static_cast<std::uint32_t>(pool) << 16) |
                                  number};
}

// 只在设计目录中表示特殊费用，不会作为 CardForm::energyCost 传入核心。
inline constexpr int kXCost = -1;
inline constexpr int kUnplayable = -2;

/***************************************************************************
  类型名称：CardInfo
  功    能：保存目录条目的名称、类别、品质、费用与可执行定义。
  说    明：playable 为空表示未提供可执行定义，形态还需通过 CanPlayForm 检查。
 ***************************************************************************/
struct CardInfo {
  battle::CardDefinitionId id;
  CardPool pool;
  std::string_view name;
  CardKind kind;
  Rarity rarity;
  std::optional<int> baseCost;
  std::optional<int> upgradedCost;
  bool multiplayerOnly;
  std::optional<battle::CardDefinition> playable;

  // 表示设计上的获取范围；实际发牌前还需按所选形态检查 CanPlayForm。
  /***************************************************************************
    函数名称：IsCharacterReward
    功    能：检查卡牌是否属于角色奖励范围。
    输入参数：multiplayer：是否为联机模式。
    返 回 值：属于角色卡池、品质符合且模式允许时为 true。
    说    明：仅接受普通、罕见和稀有牌，单机排除联机专属牌。
   ***************************************************************************/
  bool IsCharacterReward(bool multiplayer) const;
  /***************************************************************************
    函数名称：CanPlayForm
    功    能：检查指定形态是否有可执行定义。
    输入参数：upgraded：是否使用升级形态。
    返 回 值：定义存在且所需形态可用时为 true，否则为 false。
    说    明：升级牌还需检查 upgraded 字段。
   ***************************************************************************/
  bool CanPlayForm(bool upgraded) const;
};

// 目录含暂缺接口的牌。初始牌组保留所有副本，不能用删牌替代未实现的效果。
/***************************************************************************
  函数名称：CardCatalog
  功    能：读取完整卡牌设计目录。
  输入参数：无。
  返 回 值：卡牌条目列表的只读引用。
  说    明：目录包含尚未提供可执行形态的条目。
 ***************************************************************************/
const std::vector<CardInfo>& CardCatalog();
/***************************************************************************
  函数名称：FindCardInfo
  功    能：按定义编号查找目录条目。
  输入参数：id：卡牌定义编号。
  返 回 值：指向目录中条目的借用指针，未找到时返回 nullptr。
  说    明：调用方不接管条目所有权。
 ***************************************************************************/
const CardInfo* FindCardInfo(battle::CardDefinitionId id);
// 返回可执行的下一阶。普通牌变为升级形态，T21 则前进一个定义，满级或无效返回空。
/***************************************************************************
  函数名称：NextCardUpgrade
  功    能：查询卡牌可执行的下一阶。
  输入参数：entry：当前记录。
  返 回 值：下一阶牌组条目，已满级或无效时为空。
  说    明：普通牌切换升级形态，T21 前进到下一定义。
 ***************************************************************************/
std::optional<battle::DeckEntry> NextCardUpgrade(battle::DeckEntry entry);
/***************************************************************************
  函数名称：StarterDeck
  功    能：计算牌组条目列表中的初始牌组。
  输入参数：pool：可选条目的候选池。
  返 回 值：牌组条目列表。
  说    明：用于游戏内容中的登记卡牌目录、可执行定义及角色初始牌组。
 ***************************************************************************/
std::vector<battle::DeckEntry> StarterDeck(CardPool pool);

// 仅向 core 发布可结算的定义。装配方可派生此类提供角色、遗物与敌人。
// 注册表本身必须比整场战斗活得更久。
/***************************************************************************
  类型名称：CardRegistry
  功    能：将卡牌目录接入核心的 ContentRegistry 接口。
  说    明：按定义编号查找可执行牌和规则，注册表的生命周期须覆盖战斗。
 ***************************************************************************/
class CardRegistry : public battle::ContentRegistry {
 public:
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：通过 FindCardInfo 定位条目，调用者不拥有目录数据。
   ***************************************************************************/
  const battle::CardDefinition* findCard(
      battle::CardDefinitionId id) const override;
  /***************************************************************************
    函数名称：colorlessPool
    功    能：取得无色牌候选池。
    输入参数：pool：可选条目的候选池；character：角色定义编号；multiplayer：是否为联机模式；
              original：变换前的原始条目，默认为 {}。
    返 回 值：牌生成条目列表。
    说    明：覆写基类的 colorlessPool 接口。
   ***************************************************************************/
  std::vector<battle::CardGenerationEntry> colorlessPool(
      battle::ColorlessPool pool, battle::CharacterDefinitionId character,
      bool multiplayer, battle::CardDefinitionId original = {}) const override;
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findRule 接口。
   ***************************************************************************/
  const battle::IContentRule* findRule(battle::ContentRuleId id) const override;
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：未命名参数：角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const battle::CharacterDefinition* findCharacter(
      battle::CharacterDefinitionId) const override {
    return nullptr;
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：未命名参数：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const battle::RelicDefinition* findRelic(
      battle::RelicDefinitionId) const override {
    return nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：未命名参数：敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const battle::EnemyDefinition* findEnemy(
      battle::EnemyDefinitionId) const override {
    return nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：未命名参数：敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：以 nullptr 为依据。
   ***************************************************************************/
  const battle::IEnemyPolicy* findEnemyPolicy(
      battle::EnemyPolicyId) const override {
    return nullptr;
  }
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDCATALOG_H_
