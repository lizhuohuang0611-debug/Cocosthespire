#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_

#include "Battle/Actions/ActionTypes.h"

namespace cts::battle {

class ActionContext;

// 所有战斗行为的抽象基类。行为保存参数及必要的执行进度，
// 通过上下文访问权威状态；不应跨步骤保存容器元素的裸指针。
class GameAction {
 public:
  // 允许通过基类指针正确销毁派生行为对象。
  virtual ~GameAction() = default;

  // 推进当前行为。P0.3 仅传入空恢复数据，执行结果为完成或故障。
  virtual StepResult advance(ActionContext& context,
                             const ResumeInput& input) = 0;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_
