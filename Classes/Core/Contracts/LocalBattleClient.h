/***************************************************************************
  文件名称：LocalBattleClient.h
  功    能：提供单机模式下 IBattleClient 的真实适配器。
  调用关系：应用装配角色和入场记录后 start；C 通过 IBattleClient 操作。
  说    明：仅用于一个本地席位；联机本地与远程路由仍由 D 负责。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_LOCAL_BATTLE_CLIENT_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_LOCAL_BATTLE_CLIENT_H_

#include <optional>
#include <vector>

#include "Core/Contracts/BattleSystem.h"

namespace cts::battle {
/***************************************************************************
  类型名称：LocalBattleClient
  功    能：管理本地命令 ID、序号、最新快照及待消费更新。
  说    明：独占单机 BattleSystem；借用的内容库必须整场有效。
            与房主同线程调用，不等待任何表现动画。
 ***************************************************************************/
class LocalBattleClient final : public IBattleClient {
 public:
  /***************************************************************************
    函数名称：LocalBattleClient
    功    能：绑定一个可信本地席位及内容库。
    输入参数：content、player。
    返 回 值：无。
    说    明：不会自动开始战斗。
   ***************************************************************************/
  LocalBattleClient(const ContentRegistry& content, PlayerId player);
  LocalBattleClient(const LocalBattleClient&) = delete;
  LocalBattleClient& operator=(const LocalBattleClient&) = delete;

  /***************************************************************************
    函数名称：start
    功    能：开始匹配本地席位的单人战斗。
    输入参数：setup：可信入场配置。
    返 回 值：开场结果。
    说    明：配置错误保留旧状态；成功入场清理旧展示队列和序号。
              初始更新也进入 pollUpdates；界面只应消费该队列一次。
   ***************************************************************************/
  BattleStartResult start(const BattleSetup& setup);

  /***************************************************************************
    函数名称：submit
    功    能：自动分配 ID、封装本地命令，调用同一房主入口。
    输入参数：observed、command：界面所见标记及操作。
    返 回 值：该次操作的 CommandId。
    说    明：首帧前或技术停止后不可提交；已结算结果由 pollUpdates 返回。
   ***************************************************************************/
  CommandId submit(BattleViewStamp observed, BattleCommand command) override;

  /***************************************************************************
    函数名称：latestSnapshot / pollUpdates
    功    能：读取最近公开状态；取出并清空尚未消费的更新队列。
    输入参数：无。
    返 回 值：可选快照或按提交顺序排列的更新。
    说    明：pollUpdates 只影响表现层消费，不推进战斗。
   ***************************************************************************/
  std::optional<BattleSnapshot> latestSnapshot() const override;
  std::vector<BattleUpdate> pollUpdates() override;

  /***************************************************************************
    函数名称：abort
    功    能：请求中止本地战斗，并将停止更新排入队列。
    输入参数：battle、reason。
    返 回 值：房主更新（同样进入 pollUpdates）。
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
