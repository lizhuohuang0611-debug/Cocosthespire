// 场景路由：统一转场，禁止场景内部直接 replaceScene
#ifndef COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_
#define COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_

#include <memory>

#include "Common/BossTestConfig.h"

namespace cocos2d {
class Scene;
}

namespace cocosthespire {

struct TutorialRunContext;
enum class AdventureResult { Victory, Defeat, Abandoned };

class SceneRouter
{
public:
    static void GoToMainMenu();
    static void GoToCardLibrary();
    static void GoToCharacterSelect();
    static void GoToMap(std::shared_ptr<TutorialRunContext> tutorial = {});
    static void GoToBattle(std::shared_ptr<TutorialRunContext> tutorial = {});
    static bool StartTutorial();
    static void ExitTutorial(std::shared_ptr<TutorialRunContext> tutorial = {});
    static void GoToTutorialEnd(std::shared_ptr<TutorialRunContext> tutorial, bool success);
    static void GoToBossTest(const BossTestConfig& config = {},
                             BossTestResult result = BossTestResult::None);
    static bool GoToBossTestBattle(const BossTestConfig& config);
    static void GoToReward(std::shared_ptr<TutorialRunContext> tutorial = {});
    static void GoToResult(bool victory);
    static void GoToAbandonedResult();
    static void GoToOnline();
    static void GoToOnlineMap();
    static void GoToOnlineBattle();

private:
    static void Replace(cocos2d::Scene* scene, float fade_seconds = 0.3f);
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_
