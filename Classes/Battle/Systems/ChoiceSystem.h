/***************************************************************************
  文件名称：ChoiceSystem.h
  功    能：声明用于建立选择请求，检查答复并移动所选卡牌的接口和数据类型。
  调用关系：ActionExecutor持有ChoiceSession；选择行为调用规则层。
  说    明：调度由执行器负责；本规则层不读取网络或UI，不改变阶段。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CHOICE_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CHOICE_SYSTEM_H_

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "Common/Ids.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct CardInstance;

// 确认实例唯一、只属于本人指定牌区。只在本次访问中使用返回值。
/***************************************************************************
  函数名称：ChoiceSourceCard
  功    能：取得选择来源牌。
  输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；source：牌区。
  返 回 值：卡牌实例指针。
  说    明：用于战斗规则中的建立选择请求，检查答复并移动所选卡牌。
 ***************************************************************************/
const CardInstance* ChoiceSourceCard(const BattleState& state, PlayerId owner,
                                     CardInstanceId id, CardZone source);

// 与公共 ChoiceView.options 一致；强类型 ID 防止把卡牌当作实体。
/***************************************************************************
  类型名称：ChoiceOption
  功    能：为选择项定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using ChoiceOption = std::variant<EntityId, CardInstanceId>;

/***************************************************************************
  类型名称：PendingChoice
  功    能：保存当前唯一尚未消费的选择请求。
  说    明：包含 battle、request、owner、rule、options 等字段。
 ***************************************************************************/
struct PendingChoice {
  BattleId battle{};
  ChoiceRequestId request{};
  PlayerId owner{};
  TargetRule rule{};
  std::vector<ChoiceOption> options;
  // 仅房主保存筛选契约，不进入 ChoiceView 或网络协议。
  std::optional<std::vector<CardDefinitionId>> allowedDefinitions;
  // 房主抽样出的确切实例；不能让同定义的其余副本也成为候选。
  std::optional<std::vector<CardInstanceId>> allowedInstances{};
  std::vector<CardView> generatedOptions{};
  bool excludeDeckBound = false;
};

/***************************************************************************
  类型名称：ChoiceSelection
  功    能：保存已通过ChoiceSession校验的一次回应。
  说    明：仅供核心内部传递，不是网络身份认证凭据；恢复时按ID查找。
 ***************************************************************************/
struct ChoiceSelection {
  BattleId battle{};
  ChoiceRequestId request{};
  PlayerId owner{};
  TargetRule rule{};
  std::vector<ChoiceOption> values;
};

/***************************************************************************
  类型名称：ChoiceOpenResult
  功    能：区分打开等待、空结果、无法满足以及错误。
  说    明：取值包括 Opened、Empty、Unavailable、Busy、Closed 等。
 ***************************************************************************/
enum class ChoiceOpenResult {
  Opened,
  Empty,
  Unavailable,
  Busy,
  Closed,
  InvalidRule,
  InternalFault
};

/***************************************************************************
  类型名称：ChoiceReplyResult
  功    能：区分回应已接受或各种拒绝原因。
  说    明：所有拒绝均不消费当前请求。
 ***************************************************************************/
enum class ChoiceReplyResult {
  Accepted,
  NoPending,
  WrongBattle,
  WrongRequest,
  WrongOwner,
  InvalidCount,
  InvalidOption,
  DuplicateOption,
  StaleOptions,
  Closed,
  InternalFault
};

/***************************************************************************
  类型名称：ChoiceReply
  功    能：返回回应结果及可选的合法选择数据。
  说    明：只有Accepted携带selection；调用方不得使用未校验的网络值。
 ***************************************************************************/
struct ChoiceReply {
  ChoiceReplyResult result = ChoiceReplyResult::NoPending;
  std::optional<ChoiceSelection> selection;
};

/***************************************************************************
  类型名称：ChoiceSession
  功    能：维护一场战斗唯一等待请求及单调增长的请求ID。
  说    明：每场只创建一个，不可复制；房主执行线程串行调用。
 ***************************************************************************/
class ChoiceSession {
 public:
  /***************************************************************************
    函数名称：ChoiceSession
    功    能：绑定战斗身份。
    输入参数：battle：本场唯一BattleId。
    返 回 值：无。
    说    明：请求编号从1开始；跨场靠BattleId区分。
   ***************************************************************************/
  explicit ChoiceSession(BattleId battle) : battle_(battle) {}
  /***************************************************************************
    函数名称：ChoiceSession
    功    能：禁止复制构造 ChoiceSession 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  ChoiceSession(const ChoiceSession&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 ChoiceSession 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  ChoiceSession& operator=(const ChoiceSession&) = delete;

  /***************************************************************************
    函数名称：Open
    功    能：从当前真实状态生成合法候选并建立等待。
    输入参数：state：战斗状态；owner：选择归属席位；rule：选择约束；
              allowed_definitions：允许出现的卡牌定义集合，默认为 std::nullopt；
              allowed_instances：允许选择的实例集合，默认为 std::nullopt；
              generated_options：生成选项，默认为 {}；
              exclude_deck_bound：是否排除绑定永久牌组的牌，默认为 false。
    返 回 值：选择请求的建立结果。
    说    明：不自动降低minCount；没有实际需要时不分配请求ID。
   ***************************************************************************/
  ChoiceOpenResult Open(
      const BattleState& state, PlayerId owner, const TargetRule& rule,
      const std::optional<std::vector<CardDefinitionId>>& allowed_definitions =
          std::nullopt,
      const std::optional<std::vector<CardInstanceId>>& allowed_instances =
          std::nullopt,
      const std::vector<CardView>& generated_options = {},
      bool exclude_deck_bound = false);

  /***************************************************************************
    函数名称：Submit
    功    能：验证回应并一次性消费匹配的请求。
    输入参数：state：真实战斗；battle：战斗场次；request：选择请求编号；owner：已认证席位；
              values：按选择顺序提交的选项。
    返 回 值：选择答复。
    说    明：同时核对原候选及实时候选；拒绝时保留等待。
   ***************************************************************************/
  ChoiceReply Submit(const BattleState& state, BattleId battle,
                     ChoiceRequestId request, PlayerId owner,
                     const std::vector<ChoiceOption>& values);

  /***************************************************************************
    函数名称：pending
    功    能：复制当前待选择数据供可信入口读取。
    输入参数：无。
    返 回 值：可选请求副本。
    说    明：不会泄露可修改内部请求的引用。
   ***************************************************************************/
  std::optional<PendingChoice> pending() const { return pending_; }

  /***************************************************************************
    函数名称：Abort
    功    能：房间中止时清理请求并关闭本场选择会话。
    输入参数：无。
    返 回 值：无。
    说    明：不可重新打开；新战斗创建新的会话。
   ***************************************************************************/
  void Abort() noexcept;

  /***************************************************************************
    函数名称：hasPending
    功    能：查询是否有等待请求。
    输入参数：无。
    返 回 值：有等待则true。
    说    明：不复制候选列表。
   ***************************************************************************/
  bool hasPending() const noexcept { return pending_.has_value(); }

 private:
  BattleId battle_;
  std::uint64_t last_request_ = 0;
  bool aborted_ = false;
  std::optional<PendingChoice> pending_;
};

/***************************************************************************
  类型名称：ChoiceMoveResult
  功    能：表达选牌移动结果。
  说    明：非法数据不得产生部分移动；执行时故障由调用方停止核心。
 ***************************************************************************/
enum class ChoiceMoveResult { Moved, InvalidSelection, Closed, InternalFault };

/***************************************************************************
  函数名称：MoveSelectedHandCards
  功    能：按回应声明顺序将合法选择的本人手牌弃置或消耗。
  输入参数：state：真实战斗；selection：已接受回应；destination：Discard或Exhaust。
  返 回 值：选择移动结果。
  说    明：先验证全部ID，再在牌区副本中通过统一Move规则准备，成功才提交。
 ***************************************************************************/
ChoiceMoveResult MoveSelectedHandCards(BattleState& state,
                                       const ChoiceSelection& selection,
                                       CardZone destination);

/***************************************************************************
  函数名称：ValidAutomaticCardSelection
  功    能：验证并执行可信自动选牌规格。
  输入参数：spec：待解释的效果规格。
  返 回 值：规格是否合法/执行结果。
  说    明：用于战斗规则中的建立选择请求，检查答复并移动所选卡牌。
 ***************************************************************************/
bool ValidAutomaticCardSelection(const AutomaticCardSelectionSpec& spec);
/***************************************************************************
  函数名称：ApplyAutomaticCardSelection
  功    能：在当前真实牌区筛选并随机选一张或全部，原子提交移牌。
  输入参数：state：战斗状态，通过引用传入；owner：玩家身份；spec：待解释的效果规格。
  返 回 值：成功、关闭或故障。
  说    明：用于战斗规则中的建立选择请求，检查答复并移动所选卡牌。
 ***************************************************************************/
ChoiceMoveResult ApplyAutomaticCardSelection(
    BattleState& state, PlayerId owner, const AutomaticCardSelectionSpec& spec);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CHOICE_SYSTEM_H_
