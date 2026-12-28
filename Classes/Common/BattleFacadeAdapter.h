/***************************************************************************
  文件名称：BattleFacadeAdapter.h
  功    能：声明用于在界面操作、战斗命令和公开快照之间转换的接口和数据类型。
  调用关系：BattleScene 依赖 IBattleFacade，适配器独占 IBattleViewClient。
  说    明：将核心值类型映射到界面模型，区分即时反馈和等待确认的操作。
 ***************************************************************************/
#pragma once


#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleFacade.h"
#include "Common/IBattleViewClient.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：BattleFacadeAdapter
  功    能：把视图客户端适配为场景使用的 IBattleFacade。
  说    明：持有独占客户端和界面状态缓存，按命令回执跟踪出牌及结束行动。
 ***************************************************************************/
class BattleFacadeAdapter : public IBattleFacade {
 public:
  /***************************************************************************
    函数名称：BattleFacadeAdapter
    功    能：初始化 BattleFacadeAdapter 对象，接收客户端、本地玩家。
    输入参数：client：客户端，按值移交所有权；local_player：本地玩家席位。
    返 回 值：无。
    说    明：由 BattleFacadeAdapter 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit BattleFacadeAdapter(std::unique_ptr<IBattleViewClient> client,
                               battle::PlayerId local_player = battle::PlayerId{
                                   1});

  /***************************************************************************
    函数名称：GetState
    功    能：读取当前战斗的界面状态。
    输入参数：无。
    返 回 值：由实现对象持有的只读视图引用。
    说    明：从客户端读取最近快照，存在快照时刷新 view_，返回值借用适配器的缓存。
   ***************************************************************************/
  const BattleViewState& GetState() const override;
  /***************************************************************************
    函数名称：PlayCard
    功    能：根据手牌下标和界面目标构造出牌命令。
    输入参数：hand_index：手牌列表中的下标；target_enemy_id：界面中选中的敌人编号。
    返 回 值：提交结果或本地校验错误。
    说    明：从最新快照定位玩家和卡牌实例，再将界面目标转换为战斗实体。
   ***************************************************************************/
  PlayResult PlayCard(int hand_index, int target_enemy_id) override;
  /***************************************************************************
    函数名称：PreviewAttackDamage
    功    能：查询指定卡牌对敌人的攻击预览。
    输入参数：card_instance_id：手牌实例编号；enemy_id：界面敌人编号。
    返 回 值：预览伤害值，无法预览时为空。
    说    明：只读取卡面和当前状态，不提交命令或扣除目标格挡。
   ***************************************************************************/
  std::optional<int> PreviewAttackDamage(int card_instance_id,
                                         int enemy_id) const override;
  /***************************************************************************
    函数名称：EndTurn
    功    能：向客户端提交结束行动请求。
    输入参数：无。
    返 回 值：提交反馈。
    说    明：通过 Submit 跟踪该操作的回执。
   ***************************************************************************/
  PlayResult EndTurn() override;
  /***************************************************************************
    函数名称：ChooseCards
    功    能：回应当前等待中的卡牌选择。
    输入参数：card_instance_ids：选中的卡牌实例编号列表。
    返 回 值：本次操作反馈。
    说    明：使用实例编号区分同一定义的多张牌。
   ***************************************************************************/
  PlayResult ChooseCards(const std::vector<int>& card_instance_ids) override;
  /***************************************************************************
    函数名称：ChooseTargets
    功    能：回应当前等待中的实体选择。
    输入参数：entity_ids：选中的界面实体编号列表。
    返 回 值：本次操作反馈。
    说    明：按界面目标身份提交选择请求。
   ***************************************************************************/
  PlayResult ChooseTargets(const std::vector<int>& entity_ids) override;
  /***************************************************************************
    函数名称：UsePotion
    功    能：校验药水栏位和目标并提交用药请求。
    输入参数：slot：目标槽位的索引；potion_id：药水定义编号；target_id：界面实体编号，零为自身，
              负一为队友，正数为敌人。
    返 回 值：提交反馈或校验错误。
    说    明：上一条用药请求尚未确认时拒绝重复提交。
   ***************************************************************************/
  PlayResult UsePotion(std::size_t slot, int potion_id,
                       std::optional<int> target_id) override;
  /***************************************************************************
    函数名称：ConsumeEvents
    功    能：取出待播放的战斗表现事件。
    输入参数：无。
    返 回 值：事件列表。
    说    明：消费后由场景按顺序播放，避免重复播放已取出的事件。
   ***************************************************************************/
  std::vector<BattleEvent> ConsumeEvents() override;
  /***************************************************************************
    函数名称：GetPileCards
    功    能：读取指定牌区的可展示卡面。
    输入参数：pile：目标牌区。
    返 回 值：卡牌视图列表，没有可展示内容时为空。
    说    明：隐藏牌堆按定义排序，避免暴露真实顺序。
   ***************************************************************************/
  std::vector<CardViewData> GetPileCards(PileKind pile) const override;
  /***************************************************************************
    函数名称：IsOver
    功    能：判断战斗是否已结束。
    输入参数：无。
    返 回 值：战斗结束时为 true，否则为 false。
    说    明：场景据此停止接收新的战斗输入。
   ***************************************************************************/
  bool IsOver() const override;
  /***************************************************************************
    函数名称：Poll
    功    能：取出客户端的战斗更新并刷新界面缓存。
    输入参数：无。
    返 回 值：无。
    说    明：收到非空更新时调用 ApplyUpdates 并递增修订号。
   ***************************************************************************/
  void Poll() override;
  /***************************************************************************
    函数名称：CombatActionPending
    功    能：检查是否仍在等待出牌或结束行动的确认。
    输入参数：无。
    返 回 值：有待确认操作时为 true，否则为 false。
    说    明：用于限制新的输入，避免重复提交。
   ***************************************************************************/
  bool CombatActionPending() const override;
  /***************************************************************************
    函数名称：ConsumeCombatActionFailure
    功    能：取出未处理的战斗操作失败信息。
    输入参数：无。
    返 回 值：失败反馈，没有记录时为空。
    说    明：消费后清除缓存，避免同一错误反复提示。
   ***************************************************************************/
  std::optional<PlayResult> ConsumeCombatActionFailure() override;
  /***************************************************************************
    函数名称：Revision
    功    能：查询界面更新的修订号。
    输入参数：无。
    返 回 值：当前修订号。
    说    明：由适配器维护，区别于核心发布的战斗版本。
   ***************************************************************************/
  std::uint64_t Revision() const override;

 private:
  /***************************************************************************
    函数名称：LocalPlayer
    功    能：取得本地玩家。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：玩家视图指针。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  const battle::PlayerView* LocalPlayer(
      const battle::BattleSnapshot& snapshot) const;
  /***************************************************************************
    函数名称：ToViewEntity
    功    能：转为视图实体。
    输入参数：id：实体编号。
    返 回 值：转为视图实体。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  int ToViewEntity(battle::EntityId id) const;
  /***************************************************************************
    函数名称：IsLocalEntity
    功    能：判断是否本地实体。
    输入参数：id：实体编号。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  bool IsLocalEntity(battle::EntityId id) const;
  /***************************************************************************
    函数名称：IsAllyEntity
    功    能：判断是否队友实体。
    输入参数：id：实体编号。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  bool IsAllyEntity(battle::EntityId id) const;
  /***************************************************************************
    函数名称：TargetName
    功    能：取得目标名称。
    输入参数：id：实体编号。
    返 回 值：目标名称对应的文本。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  std::string TargetName(battle::EntityId id) const;
  /***************************************************************************
    函数名称：Submit
    功    能：将界面操作提交给当前战斗客户端。
    输入参数：command：待提交的战斗操作。
    返 回 值：本地操作反馈。
    说    明：先取得最新快照，出牌和结束行动需要跟踪命令回执。
   ***************************************************************************/
  PlayResult Submit(battle::BattleCommand command);
  /***************************************************************************
    函数名称：ApplyUpdates
    功    能：将战斗回执、快照和事件合入界面状态。
    输入参数：updates：待处理的更新列表；immediate：即时，默认为 std::nullopt。
    返 回 值：无。
    说    明：战斗场次变化时清理旧事件和待确认操作。
   ***************************************************************************/
  void ApplyUpdates(std::vector<battle::BattleUpdate> updates,
                    std::optional<battle::CommandId> immediate = std::nullopt);
  /***************************************************************************
    函数名称：TrackChoice
    功    能：跟踪卡牌选择来源和当前请求。
    输入参数：frame：当前状态帧。
    返 回 值：无。
    说    明：只因新出牌或新选择请求推进提示，翻页和重发不消耗步骤。
   ***************************************************************************/
  void TrackChoice(const battle::BattleFrame& frame);
  /***************************************************************************
    函数名称：ConvertSnapshot
    功    能：转换快照。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：无。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  void ConvertSnapshot(const battle::BattleSnapshot& snapshot) const;
  /***************************************************************************
    函数名称：AppendBlockDiff
    功    能：追加格挡差异。
    输入参数：snapshot：已发布的战斗状态快照。
    返 回 值：无。
    说    明：由 BattleFacadeAdapter 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AppendBlockDiff(const battle::BattleSnapshot& snapshot);
  /***************************************************************************
    函数名称：AppendEvent
    功    能：追加事件。
    输入参数：event：当前事件；snapshot：已发布的战斗状态快照。
    返 回 值：无。
    说    明：查询 BattleFacadeAdapter 当前保存的数据。
   ***************************************************************************/
  void AppendEvent(const battle::BattleEvent& event,
                   const battle::BattleSnapshot& snapshot);

  std::unique_ptr<IBattleViewClient> client_;
  battle::PlayerId local_player_;
  mutable BattleViewState view_;
  std::optional<battle::BattleId> event_battle_;
  std::vector<BattleEvent> events_;
  /***************************************************************************
    类型名称：ActionFlight
    功    能：关联等待确认的战斗和命令编号。
    说    明：用于识别出牌或结束回合的对应回执。
   ***************************************************************************/
  struct ActionFlight {
    battle::BattleId battle;
    battle::CommandId id;
    bool playing;
    std::optional<battle::CommandResult> terminal;
  };
  std::optional<ActionFlight> action_flight_;
  std::optional<PlayResult> action_failure_;
  std::optional<battle::CommandId> pending_potion_use_;
  std::optional<battle::BattleVersion> pending_potion_version_;
  std::optional<battle::CardPlayedEvent> choice_source_;
  std::optional<battle::ChoiceRequestId> choice_request_;
  std::size_t next_choice_index_ = 0;
  std::string choice_prompt_;
  mutable bool over_ = false;
  mutable bool victory_ = false;
  mutable battle::EntityId local_entity_{1};
  mutable std::vector<battle::EntityId> ally_entities_;
  mutable std::uint64_t revision_ = 1;
  int prev_player_block_ = -1;
  std::unordered_map<int, int> prev_enemy_block_;
};

}  // namespace cocosthespire
