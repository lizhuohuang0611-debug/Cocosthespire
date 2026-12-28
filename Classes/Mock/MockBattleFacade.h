/***************************************************************************
  文件名称：MockBattleFacade.h
  功    能：声明用于模拟界面使用的战斗操作及状态反馈的接口和数据类型。
  调用关系：MockBattleClient 引用本文件的声明，
            主要使用 IBattleFacade、MockContent 中的声明。
  说    明：具体实现位于 MockBattleFacade.cpp，调用方通过本文件使用模拟实现接口。
 ***************************************************************************/
// 原型用假后端：按契约实现 IBattleFacade，正式版由 A 的 BattleSystem 替换
#ifndef COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_
#define COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_

#include <string>
#include <vector>

#include "Common/IBattleFacade.h"
#include "Mock/MockContent.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：MockBattleFacade
  功    能：模拟界面使用的战斗操作及状态反馈。
  说    明：继承 IBattleFacade，实现 GetState、PlayCard、EndTurn。
 ***************************************************************************/
class MockBattleFacade : public IBattleFacade {
 public:
  /***************************************************************************
    函数名称：MockBattleFacade
    功    能：初始化 MockBattleFacade 对象，接收牌组、节点类型、玩家生命值。
    输入参数：deck：玩家永久牌组；node_type：地图节点类型；player_hp：玩家当前生命值；
              player_max_hp：玩家生命上限。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  MockBattleFacade(const std::vector<CardData>& deck, NodeType node_type,
                   int player_hp, int player_max_hp);

  /***************************************************************************
    函数名称：GetState
    功    能：读取当前战斗的界面状态。
    输入参数：无。
    返 回 值：由实现对象持有的只读视图引用。
    说    明：调用方应在当前客户端有效期间使用，后续更新可能刷新视图。
   ***************************************************************************/
  const BattleViewState& GetState() const override;
  /***************************************************************************
    函数名称：PlayCard
    功    能：在模拟战斗中处理手牌操作。
    输入参数：hand_index：手牌列表中的下标；target_enemy_id：界面中选中的敌人编号。
    返 回 值：供界面处理的出牌反馈。
    说    明：覆写基类的 PlayCard 接口。
   ***************************************************************************/
  PlayResult PlayCard(int hand_index, int target_enemy_id) override;
  /***************************************************************************
    函数名称：EndTurn
    功    能：计算操作反馈中的结束回合。
    输入参数：无。
    返 回 值：供界面处理的出牌反馈。
    说    明：覆写基类的 EndTurn 接口。
   ***************************************************************************/
  PlayResult EndTurn() override;
  // 原型 Mock 不产生中途选择，仅实现接口。
  /***************************************************************************
    函数名称：ChooseCards
    功    能：回应当前等待中的卡牌选择。
    输入参数：未命名参数：数值列表对象。
    返 回 值：本次操作反馈。
    说    明：使用实例编号区分同一定义的多张牌。
   ***************************************************************************/
  PlayResult ChooseCards(const std::vector<int>&) override {
    return PlayResult::Fail(PlayCardError::kInvalidTarget,
                            "当前没有等待中的选择");
  }
  /***************************************************************************
    函数名称：ChooseTargets
    功    能：回应当前等待中的实体选择。
    输入参数：未命名参数：数值列表对象。
    返 回 值：本次操作反馈。
    说    明：按界面目标身份提交选择请求。
   ***************************************************************************/
  PlayResult ChooseTargets(const std::vector<int>&) override {
    return PlayResult::Fail(PlayCardError::kInvalidTarget,
                            "当前没有等待中的选择");
  }
  /***************************************************************************
    函数名称：ConsumeEvents
    功    能：取出待播放的战斗表现事件。
    输入参数：无。
    返 回 值：事件列表。
    说    明：消费后由场景按顺序播放，避免重复播放已取出的事件。
   ***************************************************************************/
  std::vector<BattleEvent> ConsumeEvents() override;
  /***************************************************************************
    函数名称：IsOver
    功    能：读取战斗结束。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 battle_over_。
   ***************************************************************************/
  bool IsOver() const override { return battle_over_; }

 private:
  /***************************************************************************
    类型名称：EnemyState
    功    能：维护全体玩家共享的单个敌人状态。
    说    明：保存意图及对应的可信计划，执行前需重新核对目标。
   ***************************************************************************/
  struct EnemyState {
    mock::EnemySpec spec;
    int id = 100;
    int hp = 30;
    int block = 0;
    std::vector<StatusStack> statuses;
    IntentView intent;
    bool alive = true;
    int pattern = 0;
  };

  /***************************************************************************
    函数名称：DrawCards
    功    能：抽牌卡牌。
    输入参数：count：本次处理的数量。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void DrawCards(int count);
  /***************************************************************************
    函数名称：ShuffleDiscardIntoDraw
    功    能：洗牌弃牌写入抽牌。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ShuffleDiscardIntoDraw();
  /***************************************************************************
    函数名称：StartPlayerTurn
    功    能：开始玩家回合。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void StartPlayerTurn();
  /***************************************************************************
    函数名称：RunEnemyTurn
    功    能：执行敌人回合。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RunEnemyTurn();
  /***************************************************************************
    函数名称：RefreshIntents
    功    能：刷新意图。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshIntents();

  /***************************************************************************
    函数名称：DealDamageToEnemy
    功    能：造成伤害转为敌人。
    输入参数：enemy：敌人状态，通过引用传入；amount：本次数值变化量。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void DealDamageToEnemy(EnemyState& enemy, int amount);
  /***************************************************************************
    函数名称：DealDamageToPlayer
    功    能：造成伤害转为玩家。
    输入参数：amount：本次数值变化量。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void DealDamageToPlayer(int amount);
  /***************************************************************************
    函数名称：AddStatus
    功    能：添加状态。
    输入参数：statuses：状态列表；type：要处理的类别；amount：本次数值变化量。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AddStatus(std::vector<StatusStack>& statuses, StatusType type,
                 int amount);
  /***************************************************************************
    函数名称：StatusAmount
    功    能：取得状态数值。
    输入参数：statuses：状态列表；type：要处理的类别。
    返 回 值：状态数值。
    说    明：查询 MockBattleFacade 当前保存的数据。
   ***************************************************************************/
  int StatusAmount(const std::vector<StatusStack>& statuses,
                   StatusType type) const;
  /***************************************************************************
    函数名称：TickPoison
    功    能：单次结算中毒。
    输入参数：statuses：状态列表；owner_id：持有者编号；player_owner：是否玩家持有者。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void TickPoison(std::vector<StatusStack>& statuses, int owner_id,
                  bool player_owner);
  /***************************************************************************
    函数名称：DecayStatuses
    功    能：衰减状态。
    输入参数：statuses：状态列表。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void DecayStatuses(std::vector<StatusStack>& statuses);

  /***************************************************************************
    函数名称：PushEvent
    功    能：压入事件。
    输入参数：type：要处理的类别；source：操作来源；target：效果作用的目标；value：待处理的值；
              text：待处理的文本。
    返 回 值：无。
    说    明：查询 MockBattleFacade 当前保存的数据。
   ***************************************************************************/
  void PushEvent(BattleEventType type, int source, int target, int value,
                 const std::string& text);
  /***************************************************************************
    函数名称：PushLog
    功    能：压入日志。
    输入参数：text：待处理的文本。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void PushLog(const std::string& text);
  /***************************************************************************
    函数名称：CheckBattleOver
    功    能：检查战斗结束。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleFacade 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void CheckBattleOver();

  mutable BattleViewState view_;
  std::vector<CardData> draw_pile_;
  std::vector<CardData> discard_pile_;
  std::vector<CardData> hand_;
  std::vector<CardData> exhaust_pile_;
  std::vector<EnemyState> enemies_;
  std::vector<BattleEvent> events_;

  int player_hp_ = 80;
  int player_max_hp_ = 80;
  int player_block_ = 0;
  int energy_ = 3;
  int max_energy_ = 3;
  std::vector<StatusStack> player_statuses_;

  TurnPhase phase_ = TurnPhase::kPlayerTurn;
  int turn_number_ = 1;
  bool battle_over_ = false;
  bool victory_ = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_MOCK_MOCK_BATTLE_FACADE_H_
