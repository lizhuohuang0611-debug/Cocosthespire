/***************************************************************************
  文件名称：CardTriggers.h
  功    能：声明用于安装、匹配及清理卡牌触发器，登记延迟效果的接口和数据类型。
  调用关系：出牌、抽牌和移牌等流程通过 ActionContext 登记触发效果。
  说    明：触发器按时机匹配，实际效果由后续行为执行。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDTRIGGERS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDTRIGGERS_H_

#include <memory>
#include "Battle/Actions/GameAction.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct PlayerState;

// 生成并验证本场能力、延迟效果和实例修改。旧角色/遗物钩子仍使用原安全白名单。
/***************************************************************************
  函数名称：MakeCardRuleAction
  功    能：根据基础效果规格构造卡牌规则行为。
  输入参数：actor：发起效果的实体编号；targets：按选择顺序提供的目标集合；effect：当前效果；
            registry：供查找定义和规则的内容注册表。
  返 回 值：由调用方接管的行为对象。
  说    明：通过内容库核对规则与效果参数。
 ***************************************************************************/
std::unique_ptr<GameAction> MakeCardRuleAction(
    EntityId actor, const std::vector<EntityId>& targets,
    const PrimitiveEffectSpec& effect, const ContentRegistry& registry);
/***************************************************************************
  函数名称：MakePaidFixedCardTrigger
  功    能：构造支付固定费用后的触发行为。
  输入参数：actor：发起效果的实体编号。
  返 回 值：由调用方接管的行为对象。
  说    明：由出牌过程安排执行。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePaidFixedCardTrigger(EntityId actor);
/***************************************************************************
  函数名称：MakePlayedTrigger
  功    能：构造出牌时触发的行为。
  输入参数：actor：发起效果的实体编号；kind：本次操作的类别；card：卡牌实例编号。
  返 回 值：由调用方接管的行为对象。
  说    明：以施放者、卡牌类别和实例编号关联本次出牌。
 ***************************************************************************/
std::unique_ptr<GameAction> MakePlayedTrigger(EntityId actor, CardClass kind,
                                              CardInstanceId card);
/***************************************************************************
  函数名称：QueueCardTriggers
  功    能：匹配当前触发时机并登记符合条件的卡牌效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；timing：触发时机；
            other：参与操作的另一个对象，默认为 {}；kind：本次操作的类别，
            默认为 CardClass::Other；card：卡牌实例编号，默认为 {}；attacker：攻击者，
            默认为 {}。
  返 回 值：无。
  说    明：按安装顺序检查触发器，结合出牌类别和关联实体筛选。
 ***************************************************************************/
void QueueCardTriggers(ActionContext& context, EntityId actor,
                       CardTiming timing, EntityId other = {},
                       CardClass kind = CardClass::Other,
                       CardInstanceId card = {}, EntityId attacker = {});
/***************************************************************************
  函数名称：OnCardExhausted
  功    能：处理卡牌进入消耗区后的触发效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；actor：发起效果的实体编号；card：卡牌实例编号；
            active：是否活跃，默认为 true。
  返 回 值：无。
  说    明：按来源牌及是否主动消耗区分处理路径。
 ***************************************************************************/
void OnCardExhausted(ActionContext& context, EntityId actor,
                     CardInstanceId card, bool active = true);
/***************************************************************************
  函数名称：OnSelectionMoved
  功    能：处理选择结果中的卡牌移动。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家状态。
  返 回 值：无。
  说    明：使用玩家当前的选择记录。
 ***************************************************************************/
void OnSelectionMoved(ActionContext& context, const PlayerState& owner);
/***************************************************************************
  函数名称：OnRealDraw
  功    能：处理实际抽到一张牌时的触发效果。
  输入参数：context：当前行为访问状态及登记后续效果的上下文；owner：玩家状态，通过引用传入；id：卡牌实例编号。
  返 回 值：无。
  说    明：以被抽到的实例为来源，区分实际抽牌和其他移牌操作。
 ***************************************************************************/
void OnRealDraw(ActionContext& context, PlayerState& owner, CardInstanceId id);
/***************************************************************************
  函数名称：RecordKillReward
  功    能：登记本次出牌触发的击杀奖励。
  输入参数：owner：玩家状态，通过引用传入。
  返 回 值：写入成功或无需登记时为 true，累加失败时为 false。
  说    明：同时核对来源牌和执行序号，避免把其他出牌的击杀计入本次。
 ***************************************************************************/
bool RecordKillReward(PlayerState& owner);
/***************************************************************************
  函数名称：KeepBlock
  功    能：判断本轮清理时是否保留格挡。
  输入参数：state：战斗状态；owner：玩家状态。
  返 回 值：保留轮次有效或存在已生效的保留触发器时为 true。
  说    明：先检查持续轮次，再查找匹配的状态。
 ***************************************************************************/
bool KeepBlock(const BattleState& state, const PlayerState& owner);
/***************************************************************************
  函数名称：ExpireCardTriggers
  功    能：清除已过期的卡牌触发器。
  输入参数：owner：玩家状态，通过引用传入；round：当前轮次。
  返 回 值：无。
  说    明：删除击杀和本回合到期的规则，再处理跨轮次触发器。
 ***************************************************************************/
void ExpireCardTriggers(PlayerState& owner, std::uint32_t round);
}  // namespace cts::battle
#endif
