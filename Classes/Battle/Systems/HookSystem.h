/***************************************************************************
  文件名称：HookSystem.h
  功    能：声明可信角色/遗物钩子注册与执行行为。
  调用关系：TurnManager 在约定时机创建 HookDispatchAction；B 提供 HookSpec。
  说    明：优先级低者先执行，同值按席位、注册顺序；当前仅支持安全的基础效果。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HOOKSYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HOOKSYSTEM_H_

#include <memory>
#include <optional>
#include <vector>

#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentTypes.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

struct BattleState;

/***************************************************************************
  类型名称：RegisteredHook
  功    能：绑定一次角色或遗物钩子到所属实体。
  说    明：同一所有者的 vector 插入顺序代表来源登记顺序及定义内顺序。
 ***************************************************************************/
struct RegisteredHook {
  EntityId owner{};
  HookSpec hook{};

  // 运行时自定义规则使用的可信注册表，非拥有型指针。
  const ContentRegistry* registry = nullptr;
};

/***************************************************************************
  类型名称：HookSystem
  功    能：提供钩子内容验证和确定顺序。
  说    明：不直接写状态；允许 Actor 格挡、抽牌、施加状态及仅返回上述效果的自定义规则。
 ***************************************************************************/
class HookSystem {
 public:
  /***************************************************************************
    函数名称：Valid
    功    能：检查钩子所属席位及支持的效果规格。
    输入参数：state：权威战斗；hooks：可信注册列表。
    返 回 值：合法则 true。
    说    明：禁止当前执行器无法安全局部取消的自伤钩子和未实现的复杂效果。
   ***************************************************************************/
  static bool Valid(const BattleState& state,
                    const std::vector<RegisteredHook>& hooks);
};

/***************************************************************************
  类型名称：HookDispatchAction
  功    能：收集本次时机中符合条件的钩子并安排依赖行为。
  说    明：以不可变注册列表为输入；owner 为空只用于全局 BattleStarted。
 ***************************************************************************/
class HookDispatchAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：HookDispatchAction
    功    能：保存本次触发时机、所有者及注册数据。
    输入参数：hooks：只读共享列表；point：时机；owner：可选所属实体。
    返 回 值：无。
    说    明：使用共享所有权，允许配置在动作完成前一直有效。
   ***************************************************************************/
  HookDispatchAction(std::shared_ptr<const std::vector<RegisteredHook>> hooks,
                     HookPoint point, std::optional<EntityId> owner);

  /***************************************************************************
    函数名称：advance
    功    能：验证、筛选、稳定排序并登记各钩子行为。
    输入参数：context：真实战斗；恢复输入不用。
    返 回 值：完成、取消或故障。
    说    明：单个钩子的完整派生效果先于下一个钩子。
   ***************************************************************************/
  StepResult advance(ActionContext& context,
                     const ResumeInput& input) override;

 private:
  std::shared_ptr<const std::vector<RegisteredHook>> hooks_;
  HookPoint point_;
  std::optional<EntityId> owner_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_HOOKSYSTEM_H_
