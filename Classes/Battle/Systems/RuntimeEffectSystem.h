/***************************************************************************
  文件名称：RuntimeEffectSystem.h
  功    能：提供基础效果与自定义规则的统一准备入口。
  调用关系：PlayCardSystem、ContentAssembly、HookSystem 调用 Resolve。
  说    明：规则对象由可信注册表拥有；本模块只借用整场有效的指针。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RUNTIME_EFFECT_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RUNTIME_EFFECT_SYSTEM_H_

#include <optional>
#include <vector>

#include "Battle/Systems/EffectResolver.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

/***************************************************************************
  类型名称：RuntimeEffectSystem
  功    能：准备有序行为列表，并延迟求值 CustomEffectSpec。
  说    明：基础效果复用 EffectResolver；除自身效果外仅开战允许施加敌方群体状态。
 ***************************************************************************/
class RuntimeEffectSystem {
 public:
  /***************************************************************************
    函数名称：Resolve
    功    能：预检所有静态规格，创建尚未执行的行为。
    输入参数：effects：规格；actor：施放者；targets：已校验命令目标；
              registry：可选可信内容库；hook：可选触发时机；
              allow_choice：仅可信卡牌入口允许选牌配对。
    返 回 值：有序行为列表或 InvalidEffect。
    说    明：不求值自定义规则，不读取或修改战斗；没有内容库时拒绝自定义规则。
   ***************************************************************************/
  static EffectResolution Resolve(
      const std::vector<EffectSpec>& effects, EntityId actor,
      const std::vector<EntityId>& targets,
      const ContentRegistry* registry = nullptr,
      std::optional<HookPoint> hook = std::nullopt,
      bool allow_choice = false, bool card_attack = false, bool card_modifier = true,
      std::optional<EntityId> actor_status_source = std::nullopt);
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RUNTIME_EFFECT_SYSTEM_H_
