/***************************************************************************
  文件名称：RuntimeEffectSystem.h
  功    能：声明用于根据运行时状态解析效果并构造后续行为的接口和数据类型。
  调用关系：PlayCardSystem、ContentAssembly、HookSystem调用Resolve。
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
  功    能：准备有序行为列表，并延迟求值CustomEffectSpec。
  说    明：基础效果复用EffectResolver；除自身效果外仅开战允许施加敌方群体状态。
 ***************************************************************************/
class RuntimeEffectSystem {
 public:
  /***************************************************************************
    函数名称：Resolve
    功    能：预检所有静态规格，创建尚未执行的行为。
    输入参数：effects：按声明顺序排列的效果；actor：发起效果的实体编号；targets：已校验命令目标；
              registry：可选可信内容库，默认为 nullptr；hook：可选触发时机，
              默认为 std::nullopt；allow_choice：仅可信卡牌入口允许选牌配对，
              默认为 false；card_attack：是否按卡牌攻击处理，默认为 false；
              card_modifier：是否应用卡牌修正，默认为 true；
              actor_status_source：施放者状态的来源实体，默认为 std::nullopt。
    返 回 值：有序行为列表或InvalidEffect。
    说    明：不求值自定义规则，不读取或修改战斗；没有内容库时拒绝自定义规则。
   ***************************************************************************/
  static EffectResolution Resolve(
      const std::vector<EffectSpec>& effects, EntityId actor,
      const std::vector<EntityId>& targets,
      const ContentRegistry* registry = nullptr,
      std::optional<HookPoint> hook = std::nullopt, bool allow_choice = false,
      bool card_attack = false, bool card_modifier = true,
      std::optional<EntityId> actor_status_source = std::nullopt);
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_RUNTIME_EFFECT_SYSTEM_H_
