// 场景路由：统一转场，禁止场景内部直接 replaceScene
#ifndef COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_
#define COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_

#include "Common/BossTestConfig.h"

namespace cocos2d {
class Scene;
}

namespace cocosthespire {

class SceneRouter
{
public:
    static void GoToMainMenu();
    static void GoToCardLibrary();
    static void GoToCharacterSelect();
    static void GoToMap();
    static void GoToBattle();
    static void GoToBossTest(const BossTestConfig& config = {},
                             BossTestResult result = BossTestResult::None);
    static bool GoToBossTestBattle(const BossTestConfig& config);
    static void GoToReward();
    static void GoToResult(bool victory);
    static void GoToOnline();
    static void GoToOnlineMap();
    static void GoToOnlineBattle();

private:
    static void Replace(cocos2d::Scene* scene, float fade_seconds = 0.3f);
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_SCENE_ROUTER_H_
