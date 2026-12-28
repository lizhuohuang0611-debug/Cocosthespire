/***************************************************************************
  文件名称：LocalBattleClient.h
  功    能：声明用于为单机席位封装战斗命令并缓存待消费的更新的接口和数据类型。
  调用关系：应用装配角色和入场记录后start；C通过IBattleClient操作。
  说    明：仅用于一个本地席位；联机本地与远程路由仍由D负责。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_LOCAL_BATTLE_CLIENT_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_LOCAL_BATTLE_CLIENT_H_

#include <optional>
#include <vector>

#include "Core/Contracts/BattleSystem.h"

namespace cts::battle {
/***************************************************************************
  类型名称：LocalBattleClient
  功    能：管理本地命令ID、序号、最新快照及待消费更新。
  说    明：独占单机BattleSystem；借用的内容库必须整场有效。与房主同线程调用，不等待任何表现动画。
 ***************************************************************************/
class LocalBattleClient final : public IBattleClient {
 public:
  /***************************************************************************
    函数名称：LocalBattleClient
    功    能：绑定一个可信本地席位及内容库。
    输入参数：content：提供可信定义和规则的内容库；player：玩家身份。
    返 回 值：无。
    说    明：不会自动开始战斗。
   ***************************************************************************/
  LocalBattleClient(const ContentRegistry& content, PlayerId player);
  /***************************************************************************
    函数名称：LocalBattleClient
    功    能：禁止复制构造 LocalBattleClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  LocalBattleClient(const LocalBattleClient&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 LocalBattleClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  LocalBattleClient& operator=(const LocalBattleClient&) = delete;

  /***************************************************************************
    函数名称：start
    功    能：开始匹配本地席位的单人战斗。
    输入参数：setup：可信入场配置。
    返 回 值：开场结果。
    说    明：配置错误保留旧状态；成功入场清理旧展示队列和序号。初始更新也进入pollUpdates；
              界面只应消费该队列一次。
   ***************************************************************************/
  BattleStartResult start(const BattleSetup& setup);

  /***************************************************************************
    函数名称：submit
    功    能：按界面所见的战斗版本提交操作。
    输入参数：observed：发起操作时所见的战斗标记；command：界面所见标记及操作。
    返 回 值：本次提交的命令编号。
    说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
   ***************************************************************************/
  CommandId submit(BattleViewStamp observed, BattleCommand command) override;

  /***************************************************************************
    函数名称：latestSnapshot
    功    能：读取最近一次发布的战斗快照。
    输入参数：无。
    返 回 值：最新快照副本，尚无快照时为空。
    说    明：读取不消费更新队列。
   ***************************************************************************/
  std::optional<BattleSnapshot> latestSnapshot() const override;
  /***************************************************************************
    函数名称：pollUpdates
    功    能：取出尚未消费的战斗更新。
    输入参数：无。
    返 回 值：按顺序排列的更新列表。
    说    明：取出后清空待消费队列。
   ***************************************************************************/
  std::vector<BattleUpdate> pollUpdates() override;

  /***************************************************************************
    函数名称：abort
    功    能：请求中止本地战斗，并将停止更新排入队列。
    输入参数：battle：战斗场次；reason：触发处理的原因。
    返 回 值：房主更新（同样进入pollUpdates）。
    说    明：不写入冒险存档；不匹配的场次不产生队列项。
   ***************************************************************************/
  BattleUpdate abort(BattleId battle, BattleStopReason reason);

 private:
  /***************************************************************************
    函数名称：AcceptUpdate
    功    能：保存最新快照和待消费更新，采纳本席位回执序号。
    输入参数：update：房主结果。
    返 回 值：无。
    说    明：回执只向前推进序号；停止标志阻止后续提交。
   ***************************************************************************/
  void AcceptUpdate(BattleUpdate update);

  BattleSystem core_;
  PlayerId player_;
  std::optional<BattleId> battle_;
  std::uint64_t next_id_ = 1;
  ClientSequence next_sequence_ = 1;
  bool stopped_ = false;
  std::optional<BattleSnapshot> latest_;
  std::vector<BattleUpdate> updates_;
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_LOCAL_BATTLE_CLIENT_H_
