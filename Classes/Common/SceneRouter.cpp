#include "Common/SceneRouter.h"

#include "cocos2d.h"
#include "Scenes/Scenes.h"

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
void SceneRouter::GoToMap()
{
    Replace(CreateMapScene());
}
void SceneRouter::GoToBattle()
{
    Replace(CreateBattleScene(), 0.45f);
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
void SceneRouter::GoToReward()
{
    Replace(CreateRewardScene());
}
void SceneRouter::GoToResult(bool victory)
{
    Replace(CreateResultScene(victory), 0.5f);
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
