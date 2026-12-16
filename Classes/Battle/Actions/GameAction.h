// 文件职责：定义所有战斗行为必须继承的抽象基类。
// 调用关系：伤害、抽牌等具体行为实现 advance()；ActionExecutor
// 通过 GameAction 指针调用这个函数，不需要知道实际派生类的类型。

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_

#include "Battle/Actions/ActionTypes.h"

namespace cts::battle {

// 前置声明：这里只需要知道类的名字，因为参数是引用。
// 实现具体行为时再包含 ActionContext.h，减少头文件之间的依赖。
class ActionContext;

// 所有战斗行为的抽象基类。行为保存参数及必要的执行进度，
// 通过上下文访问权威状态；不应跨步骤保存容器元素的裸指针。
class GameAction {
 public:
  // 允许通过基类指针正确销毁派生行为对象。
  virtual ~GameAction() = default;

  // 推进当前行为。P0.3 仅传入空恢复数据，执行结果为完成或故障。
  // = 0 表示纯虚函数：基类不实现具体效果，子类必须实现它。
  virtual StepResult advance(ActionContext& context,
                             const ResumeInput& input) = 0;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_GAME_ACTION_H_
