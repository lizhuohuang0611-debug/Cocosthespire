/***************************************************************************
  文件名称：TurnManager.h
  功    能：推进回合阶段并协调出牌、用药和敌方行动。
  调用关系：可信的Core装配者创建；
            通过StartFirstRound、TryPlay、EndTurn、CancelEndTurn推进。
  说    明：不接受客户端提供的配置；后续BattleSystem将接入真正的ContentRegistry和AI。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_TURNMANAGER_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_TURNMANAGER_H_

#include <cstdint>
#include <memory>
#include <vector>

#include "Battle/Systems/PlayCardSystem.h"
#include "Battle/Systems/EventRelicRuntime.h"
#include "Common/Ids.h"
#include "Core/Contracts/ContentTypes.h"
#include "Battle/Systems/HookSystem.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

class ActionExecutor;

/***************************************************************************
  类型名称：SeatRoundConfig
  功    能：保存一个固定席位的轮初配置。
  说    明：由可信内容装配者从角色定义取得；独立于当前剩余能量。
 ***************************************************************************/
struct SeatRoundConfig {
  PlayerId player{};
  int baseEnergy = 3;
  std::uint32_t drawPerTurn = 5;
  std::vector<DragonRelicEffect> dragonEffects;
  bool drawOnFirstHeavyAttack = false;
  EventRelicState eventRelics{};
};

/***************************************************************************
  类型名称：EnemyTurnConfig
  功    能：保存测试用敌人固定攻击。
  说    明：不是正式AI策略；每次行动时选择第一个存活玩家。
 ***************************************************************************/
struct EnemyTurnConfig {
  EntityId enemy{};
  int attack = 0;

  // nullptr 表示旧 P3 固定攻击；非空策略由注册表保持整场有效。
  const IEnemyPolicy* policy = nullptr;
  BossMechanic mechanic = BossMechanic::None;
  int openingBlock = 0;
  int openingArtifact = 0;
  std::optional<std::int32_t> secondPhaseHp;
  std::optional<EntityId> bossParent;
  std::vector<ApplyStatusSpec> openingStatuses{};
  MonsterMechanic monster = MonsterMechanic::None;
};

/***************************************************************************
  类型名称：TurnConfig
  功    能：集中保存当前原型的可信回合数据。
  说    明：卡牌定义供回合末保留判定；正式注册表、意图和随机AI后续接入。
 ***************************************************************************/
struct TurnConfig {
  std::vector<SeatRoundConfig> seats;
  std::vector<EnemyTurnConfig> enemies;
  std::vector<CardDefinition> cards;

  // 可信角色与遗物注册项；由应用装配者按来源顺序填充。
  std::vector<RegisteredHook> hooks;

  // 首轮开战时派生敌人决策流的战斗种子。
  std::uint64_t enemyDecisionSeed = 0;

  // 可信内容提供者必须比整场战斗及所有派生行为活得更久。
  const ContentRegistry* registry = nullptr;
};

/***************************************************************************
  类型名称：TurnResult
  功    能：区分规则拒绝、正常动作及回合推进结果。
  说    明：内部入口返回值，不替代公共CommandResult。
 ***************************************************************************/
enum class TurnResult {
  Applied,
  Advanced,
  NoTransition,
  Busy,
  BattleClosed,
  WrongPhase,
  UnknownPlayer,
  PlayerDead,
  AlreadyReady,
  NotReady,
  VictoryLocked,
  Defeat,
  InternalFault,
  WaitingForInput
};

/***************************************************************************
  类型名称：TurnManager
  功    能：在稳定结算点检查Ready，并安排统一回合链。
  说    明：引用同一执行器，拥有只读配置；动作持有shared_ptr，避免配置悬空。
 ***************************************************************************/
class TurnManager {
 public:
  /***************************************************************************
    函数名称：TurnManager
    功    能：绑定一场战斗与可信回合配置。
    输入参数：executor：权威执行器；config：本场配置。
    返 回 值：无。
    说    明：配置按值传入并保存；执行器必须比管理器活得更久。
   ***************************************************************************/
  TurnManager(ActionExecutor& executor, TurnConfig config);

  /***************************************************************************
    函数名称：StartFirstRound
    功    能：从已建堆、已洗牌的Initialization状态进入首轮。
    输入参数：无。
    返 回 值：Advanced、规则拒绝或故障。
    说    明：不负责自动建堆或种子初始化；round必须为0。
   ***************************************************************************/
  TurnResult StartFirstRound();

  /***************************************************************************
    函数名称：EndTurn
    功    能：登记本人Ready，然后在稳定点检查是否全员就绪。
    输入参数：player：已认证的玩家。
    返 回 值：Applied表示仍等待队友；Advanced表示已完成敌方和下一轮。
    说    明：一旦最后一个存活席位Ready，便关闭撤销窗口。
   ***************************************************************************/
  TurnResult EndTurn(PlayerId player);

  /***************************************************************************
    函数名称：CancelEndTurn
    功    能：撤销尚未提交阶段切换的本人Ready。
    输入参数：player：已认证玩家。
    返 回 值：Applied或明确拒绝。
    说    明：只在PlayerAction中允许；不移动牌或恢复能量。
   ***************************************************************************/
  TurnResult CancelEndTurn(PlayerId player);

  /***************************************************************************
    函数名称：AdvanceIfReady
    功    能：稳定结算点检查所有存活席位是否Ready。
    输入参数：无。
    返 回 值：NoTransition、Advanced、终局或故障等。
    说    明：可在出牌导致队友死亡后调用；先检查终局。
   ***************************************************************************/
  TurnResult AdvanceIfReady();

  /***************************************************************************
    函数名称：TryPlay
    功    能：使用可信配置查卡牌并调用已有PlayCardSystem，再检查回合门槛。
    输入参数：player：玩家身份；card：卡牌实例编号；targets：玩家选择的实体。
    返 回 值：原PlayCardResult，或后续回合终局/故障结果。
    说    明：仅在出牌最终完成后检查回合切换，等待选择时保留当前行为链。
   ***************************************************************************/
  PlayCardResult TryPlay(PlayerId player, CardInstanceId card,
                         const std::vector<EntityId>& targets);

  /***************************************************************************
    函数名称：UsePotion
    功    能：恢复本场等待中的出牌，并在最终完成后推进回合。
    输入参数：player：玩家身份；definition：内容库中的定义；targets：按选择顺序提供的目标集合；
              slot：目标槽位的索引，默认为 std::nullopt。
    返 回 值：回应结果及出牌结果。
    说    明：普通入口等待期间仍返回Busy。
   ***************************************************************************/
  PlayCardResult UsePotion(PlayerId player, const PotionDefinition& definition,
                           const std::vector<EntityId>& targets,
                           std::optional<std::uint32_t> slot = std::nullopt);

  /***************************************************************************
    函数名称：ResumePlay
    功    能：通过原出牌入口恢复并处理结算后的门槛。
    输入参数：battle：战斗场次；request：选择请求编号；owner：玩家身份；values：按选择顺序提交的选项。
    返 回 值：回应和出牌状态。
    说    明：继续原行为链，若仍待选择则保持暂停，结束后再检查就绪状态。
   ***************************************************************************/
  PlayResumeResult ResumePlay(BattleId battle, ChoiceRequestId request,
                              PlayerId owner,
                              const std::vector<ChoiceOption>& values);

 private:
  /***************************************************************************
    函数名称：AfterPlay
    功    能：在出牌最终结算后刷新意图并检查Ready。
    输入参数：result：出牌结果。
    返 回 值：最终出牌结果。
    说    明：等待和拒绝不进入稳定点。
   ***************************************************************************/
  PlayCardResult AfterPlay(PlayCardResult result);
  ActionExecutor& executor_;
  std::shared_ptr<const TurnConfig> config_;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_TURNMANAGER_H_
