/***************************************************************************
  文件名称：SceneRouter.cpp
  功    能：实现统一创建和切换游戏场景。
  调用关系：调用 Scenes.h 声明的场景工厂，通过 Director 启动或替换场景。
  说    明：首个场景直接启动，后续切换使用淡入淡出过渡。
 ***************************************************************************/
#include "Common/SceneRouter.h"

#include <algorithm>

#include "cocos2d.h"
#include "Common/TutorialRunContext.h"
#include "Common/TutorialScenario.h"
#include "Scenes/Scenes.h"
#include "UI/TutorialOverlay.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：SceneRouter::Replace
  功    能：启动首个场景或切换到目标场景。
  输入参数：scene：场景；fade_seconds：淡入淡出时长，单位为秒。
  返 回 值：无。
  说    明：忽略空场景，已有运行场景时使用 TransitionFade 过渡。
 ***************************************************************************/
void SceneRouter::Replace(cocos2d::Scene* scene, float fade_seconds) {
  if (scene == nullptr) {
    return;
  }
  auto* director = cocos2d::Director::getInstance();
  if (director->getRunningScene() == nullptr) {
    director->runWithScene(scene);
    return;
  }
  director->replaceScene(cocos2d::TransitionFade::create(fade_seconds, scene));
}

/***************************************************************************
  函数名称：SceneRouter::GoToMainMenu
  功    能：创建并切换到主菜单场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToMainMenu() { Replace(CreateMainMenuScene()); }
/***************************************************************************
  函数名称：SceneRouter::GoToCardLibrary
  功    能：创建并切换到牌图鉴场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToCardLibrary() { Replace(CreateCardLibraryScene()); }
/***************************************************************************
  函数名称：SceneRouter::GoToCharacterSelect
  功    能：创建并切换到角色选择场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToCharacterSelect() {
  Replace(CreateCharacterSelectScene());
}
/***************************************************************************
  函数名称：SceneRouter::GoToMap
  功    能：创建并切换到地图场景。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToMap(std::shared_ptr<TutorialRunContext> tutorial) {
  if (!tutorial || !tutorial->exiting)
    Replace(CreateMapScene(std::move(tutorial)));
}
/***************************************************************************
  函数名称：SceneRouter::GoToBattle
  功    能：创建并切换到战斗场景。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToBattle(std::shared_ptr<TutorialRunContext> tutorial) {
  if (tutorial && tutorial->exiting) return;
  if (auto* scene = CreateBattleScene(tutorial))
    Replace(scene, 0.45f);
  else if (tutorial)
    GoToTutorialEnd(std::move(tutorial), false);
}
/***************************************************************************
  函数名称：SceneRouter::StartTutorial
  功    能：开始教程。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GameSession::CreateTutorial、tutorial->session->held_potions、tutorial->session->map。
 ***************************************************************************/
bool SceneRouter::StartTutorial() {
  auto tutorial = std::make_shared<TutorialRunContext>();
  tutorial->session = GameSession::CreateTutorial(kTutorialSeed);
  if (!tutorial->session || !tutorial->session->held_potions().empty())
    return false;
  const auto& map = tutorial->session->map();
  const auto* node = map.Find(kTutorialNode);
  const auto available = map.AvailableNodes(tutorial->session->current_node());
  if (!node || node->type != NodeType::kBattle ||
      std::find(available.begin(), available.end(), kTutorialNode) ==
          available.end())
    return false;
  auto* scene = CreateMapScene(std::move(tutorial));
  if (!scene) return false;
  Replace(scene);
  return true;
}
/***************************************************************************
  函数名称：SceneRouter::ExitTutorial
  功    能：退出教程。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：处理过程中调用 GoToMainMenu。
 ***************************************************************************/
void SceneRouter::ExitTutorial(std::shared_ptr<TutorialRunContext> tutorial) {
  if (tutorial) {
    if (tutorial->exiting) return;
    tutorial->exiting = true;
  }
  GoToMainMenu();
}
/***************************************************************************
  函数名称：SceneRouter::GoToTutorialEnd
  功    能：创建并切换到教程结束场景。
  输入参数：tutorial：教程上下文；success：是否成功。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToTutorialEnd(std::shared_ptr<TutorialRunContext> tutorial,
                                  bool success) {
  if (!tutorial || tutorial->exiting) return;
  tutorial->exiting = true;
  // 即使允许重试，结算界面也不持有冒险实例。
  if (!success) tutorial->controller.Fail();
  Replace(TutorialOverlay::CreateEndScene(
      success && tutorial->controller.Step() == TutorialStep::Complete));
}
/***************************************************************************
  函数名称：SceneRouter::GoToBossTest
  功    能：创建并切换到首领测试场景。
  输入参数：config：本次操作的配置；result：上一步的处理结果。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToBossTest(const BossTestConfig& config,
                               BossTestResult result) {
  Replace(CreateBossTestScene(config, result));
}
/***************************************************************************
  函数名称：SceneRouter::GoToBossTestBattle
  功    能：创建并切换到首领测试战斗场景。
  输入参数：config：本次操作的配置。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
bool SceneRouter::GoToBossTestBattle(const BossTestConfig& config) {
  auto* scene = CreateBossTestBattleScene(config);
  if (scene == nullptr) {
    return false;
  }
  Replace(scene, 0.45f);
  return true;
}
/***************************************************************************
  函数名称：SceneRouter::GoToReward
  功    能：创建并切换到奖励场景。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToReward(std::shared_ptr<TutorialRunContext> tutorial) {
  if (tutorial && tutorial->exiting) return;
  if (auto* scene = CreateRewardScene(tutorial))
    Replace(scene);
  else if (tutorial)
    GoToTutorialEnd(std::move(tutorial), false);
}
/***************************************************************************
  函数名称：SceneRouter::GoToResult
  功    能：创建并切换到结果场景。
  输入参数：victory：是否获胜。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToResult(bool victory) {
  Replace(CreateResultScene(victory ? AdventureResult::Victory
                                    : AdventureResult::Defeat),
          0.5f);
}
/***************************************************************************
  函数名称：SceneRouter::GoToAbandonedResult
  功    能：创建并切换到已放弃结果场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToAbandonedResult() {
  Replace(CreateResultScene(AdventureResult::Abandoned), 0.5f);
}
/***************************************************************************
  函数名称：SceneRouter::GoToOnline
  功    能：创建并切换到联机场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToOnline() { Replace(CreateOnlineScene()); }
/***************************************************************************
  函数名称：SceneRouter::GoToOnlineMap
  功    能：创建并切换到联机地图场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToOnlineMap() { Replace(CreateOnlineMapScene()); }
/***************************************************************************
  函数名称：SceneRouter::GoToOnlineBattle
  功    能：创建并切换到联机战斗场景。
  输入参数：无。
  返 回 值：无。
  说    明：由 Replace 交给 Director 处理场景切换。
 ***************************************************************************/
void SceneRouter::GoToOnlineBattle() {
  Replace(CreateOnlineBattleScene(), 0.45f);
}

}  // namespace cocosthespire
