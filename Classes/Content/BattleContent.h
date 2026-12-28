/***************************************************************************
  文件名称：BattleContent.h
  功    能：声明用于组装战斗注册表并检查玩家入场配置的接口和数据类型。
  调用关系：GameSession、AdventureContent、AdventureResources 引用本文件的声明，
            主要使用 Characters、StageBoss、BattleProtocol 中的声明。
  说    明：具体实现位于 BattleContent.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_BATTLECONTENT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_BATTLECONTENT_H_

#include "Content/Characters.h"
#include "Content/StageBoss.h"

#if defined(CTS_CONTENT_HAS_P5B)
#include <variant>

#include "Core/Contracts/BattleProtocol.h"
#endif

namespace cts::content {

// 应用可直接把 BattleContent() 传给 ContentAssembly::Build。
// 只登记战斗内钩子；燃烧之血等冒险奖励由战后流程读取角色资料并单独结算。
/***************************************************************************
  函数名称：BattleContent
  功    能：取得战斗内容。
  输入参数：无。
  返 回 值：内容注册表的引用。
  说    明：用于游戏内容中的组装战斗注册表并检查玩家入场配置。
 ***************************************************************************/
const battle::ContentRegistry& BattleContent();

#if defined(CTS_CONTENT_HAS_P5B)
// 只在新建角色时发放初始牌。后续入场直接使用 GameState 保存的永久记录。
/***************************************************************************
  类型名称：PlayerSetupIssue
  功    能：区分玩家入场配置发放的取值。
  说    明：取值包括 CharacterUnavailable、CardUnavailable、RelicUnavailable、InvalidHp。
 ***************************************************************************/
enum class PlayerSetupIssue {
  CharacterUnavailable,
  CardUnavailable,
  RelicUnavailable,
  InvalidHp
};
/***************************************************************************
  类型名称：PlayerSetupResult
  功    能：为玩家入场配置结果定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using PlayerSetupResult = std::variant<battle::PlayerSetup, PlayerSetupIssue>;
/***************************************************************************
  函数名称：NewPlayer
  功    能：取得新建玩家。
  输入参数：player：玩家身份；character：角色定义编号。
  返 回 值：玩家入场配置结果。
  说    明：用于游戏内容中的组装战斗注册表并检查玩家入场配置。
 ***************************************************************************/
PlayerSetupResult NewPlayer(battle::PlayerId player,
                            battle::CharacterDefinitionId character);
// 用于确认先古奖励等调整后的开局，保留已有牌组和生命，不自动补牌或补遗物。
/***************************************************************************
  函数名称：PreparePlayer
  功    能：计算玩家入场配置结果中的准备玩家。
  输入参数：player：玩家入场配置。
  返 回 值：玩家入场配置结果。
  说    明：用于游戏内容中的组装战斗注册表并检查玩家入场配置。
 ***************************************************************************/
PlayerSetupResult PreparePlayer(battle::PlayerSetup player);
#endif

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_BATTLECONTENT_H_
