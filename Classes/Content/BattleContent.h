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
const battle::ContentRegistry& BattleContent();

#if defined(CTS_CONTENT_HAS_P5B)
// 只在新建角色时发放初始牌。后续入场直接使用 GameState 保存的永久记录。
enum class PlayerSetupIssue {
  CharacterUnavailable,
  CardUnavailable,
  RelicUnavailable,
  InvalidHp
};
using PlayerSetupResult = std::variant<battle::PlayerSetup, PlayerSetupIssue>;
PlayerSetupResult NewPlayer(battle::PlayerId player,
                            battle::CharacterDefinitionId character);
// 用于确认先古奖励等调整后的开局，保留已有牌组和生命，不自动补牌或补遗物。
PlayerSetupResult PreparePlayer(battle::PlayerSetup player);
#endif

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_BATTLECONTENT_H_
