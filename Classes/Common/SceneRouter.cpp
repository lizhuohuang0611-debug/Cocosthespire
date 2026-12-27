#include "Common/SceneRouter.h"

#include <algorithm>

#include "cocos2d.h"
#include "Common/TutorialRunContext.h"
#include "Common/TutorialScenario.h"
#include "Scenes/Scenes.h"
#include "UI/TutorialOverlay.h"

namespace cocosthespire {

void SceneRouter::Replace(cocos2d::Scene* scene, float fade_seconds)
{
    if (scene == nullptr)
    {
        return;
    }
    auto* director = cocos2d::Director::getInstance();
    if (director->getRunningScene() == nullptr)
    {
        director->runWithScene(scene);
        return;
    }
    director->replaceScene(cocos2d::TransitionFade::create(fade_seconds, scene));
}

void SceneRouter::GoToMainMenu()
{
    Replace(CreateMainMenuScene());
}
void SceneRouter::GoToCardLibrary()
{
    Replace(CreateCardLibraryScene());
}
void SceneRouter::GoToCharacterSelect()
{
    Replace(CreateCharacterSelectScene());
}
void SceneRouter::GoToMap(std::shared_ptr<TutorialRunContext> tutorial)
{
    if (!tutorial || !tutorial->exiting) Replace(CreateMapScene(std::move(tutorial)));
}
void SceneRouter::GoToBattle(std::shared_ptr<TutorialRunContext> tutorial)
{
    if (tutorial && tutorial->exiting) return;
    if (auto* scene = CreateBattleScene(tutorial))
        Replace(scene, 0.45f);
    else if (tutorial)
        GoToTutorialEnd(std::move(tutorial), false);
}
bool SceneRouter::StartTutorial()
{
    auto tutorial = std::make_shared<TutorialRunContext>();
    tutorial->session = GameSession::CreateTutorial(kTutorialSeed);
    if (!tutorial->session || !tutorial->session->held_potions().empty()) return false;
    const auto& map = tutorial->session->map();
    const auto* node = map.Find(kTutorialNode);
    const auto available = map.AvailableNodes(tutorial->session->current_node());
    if (!node || node->type != NodeType::kBattle ||
        std::find(available.begin(), available.end(), kTutorialNode) == available.end()) return false;
    auto* scene = CreateMapScene(std::move(tutorial));
    if (!scene) return false;
    Replace(scene);
    return true;
}
void SceneRouter::ExitTutorial(std::shared_ptr<TutorialRunContext> tutorial)
{
    if (tutorial)
    {
        if (tutorial->exiting) return;
        tutorial->exiting = true;
    }
    GoToMainMenu();
}
void SceneRouter::GoToTutorialEnd(std::shared_ptr<TutorialRunContext> tutorial, bool success)
{
    if (!tutorial || tutorial->exiting) return;
    tutorial->exiting = true;
    // The result screen does not retain the run, even when offering a retry.
    if (!success) tutorial->controller.Fail();
    Replace(TutorialOverlay::CreateEndScene(success && tutorial->controller.Step() == TutorialStep::Complete));
}
void SceneRouter::GoToBossTest(const BossTestConfig& config, BossTestResult result)
{
    Replace(CreateBossTestScene(config, result));
}
bool SceneRouter::GoToBossTestBattle(const BossTestConfig& config)
{
    auto* scene = CreateBossTestBattleScene(config);
    if (scene == nullptr)
    {
        return false;
    }
    Replace(scene, 0.45f);
    return true;
}
void SceneRouter::GoToReward(std::shared_ptr<TutorialRunContext> tutorial)
{
    if (tutorial && tutorial->exiting) return;
    if (auto* scene = CreateRewardScene(tutorial))
        Replace(scene);
    else if (tutorial)
        GoToTutorialEnd(std::move(tutorial), false);
}
void SceneRouter::GoToResult(bool victory)
{
    Replace(CreateResultScene(victory ? AdventureResult::Victory : AdventureResult::Defeat), 0.5f);
}
void SceneRouter::GoToAbandonedResult()
{
    Replace(CreateResultScene(AdventureResult::Abandoned), 0.5f);
}
void SceneRouter::GoToOnline()
{
    Replace(CreateOnlineScene());
}
void SceneRouter::GoToOnlineMap()
{
    Replace(CreateOnlineMapScene());
}
void SceneRouter::GoToOnlineBattle()
{
    Replace(CreateOnlineBattleScene(), 0.45f);
}

}  // namespace cocosthespire
