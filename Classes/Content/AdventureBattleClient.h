/***************************************************************************
  文件名称：AdventureBattleClient.h
  功    能：将 B 的正式整局冒险入口适配为 C 使用的 IBattleClient。
  调用关系：应用层先创建 AdventureRun，再创建本客户端；地图和奖励仍调用
            AdventureRun，BattleScene 仅依赖 IBattleClient。
  说    明：只借用已有冒险对象，不拥有第二个 BattleSystem 或 GameState。
            单机单席位、同线程、同一整局仅一个命令提交入口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURE_BATTLE_CLIENT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURE_BATTLE_CLIENT_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "Content/AdventureRun.h"
#include "Core/Contracts/BattleSystem.h"

namespace cts::content {

/***************************************************************************
  类型名称：AdventureBattleClient
  功    能：分配本地命令 ID 与序号，转发开战、命令、取消与终局交接，
            缓存最近公开快照和未消费更新。
  说    明：run 必须先构造、后销毁；适配器覆盖整个冒险的生命周期，不能
            每个 BattleScene 重新构造，也不能混用 LocalBattleClient 或
            直接调用 run.Submit。联机由 D 使用 AdventureRun 另行适配。
 ***************************************************************************/
class AdventureBattleClient final : public battle::IBattleClient {
 public:
  /***************************************************************************
    函数名称：AdventureBattleClient
    功    能：绑定既有单人冒险及可信本地席位。
    输入参数：run：长期存活的冒险；player：本地玩家 ID。
    返 回 值：无；不匹配或双人冒险抛出 invalid_argument。
    说    明：必须在整局首次开战前构造；不自动开战。
   ***************************************************************************/
  AdventureBattleClient(AdventureRun& run, battle::PlayerId player);
  AdventureBattleClient(const AdventureBattleClient&) = delete;
  AdventureBattleClient& operator=(const AdventureBattleClient&) = delete;

  /***************************************************************************
    函数名称：start
    功    能：由正式冒险按当前地图房间装配并启动真实战斗。
    输入参数：id：全局不复用的战斗编号；seed：本次可信战斗种子。
    返 回 值：原始开场结果；初始更新也进入 pollUpdates 队列。
    说    明：失败保留原快照和队列；成功或开场技术中止切换场次，重置
              命令编号和序号。上一场未提交或取消时不允许覆盖。
   ***************************************************************************/
  battle::BattleStartResult start(battle::BattleId id, std::uint64_t seed);

  /***************************************************************************
    函数名称：submit
    功    能：将界面操作封装为真实命令信封，交由 AdventureRun::Submit。
    输入参数：observed：界面所见标记；command：操作值。
    返 回 值：本地分配的命令 ID；真实回执由 pollUpdates 返回。
    说    明：不篡改旧轮次或旧场次标记；非法目标等由 Core 裁决。
              未开战、已交接、已取消或技术停止时抛出 logic_error。
   ***************************************************************************/
  battle::CommandId submit(battle::BattleViewStamp observed,
                           battle::BattleCommand command) override;

  /***************************************************************************
    函数名称：latestSnapshot / pollUpdates
    功    能：读取最近发布快照，或按顺序取走并清空更新队列。
    输入参数：无。
    返 回 值：可选快照或更新列表。
    说    明：不推进规则；保留真实最后帧用于胜负/停止展示，不以局外
              治疗结果改写战斗快照。新战斗成功时清除旧场次队列。
   ***************************************************************************/
  std::optional<battle::BattleSnapshot> latestSnapshot() const override;
  std::vector<battle::BattleUpdate> pollUpdates() override;
  std::vector<battle::CardView> pileCards(battle::CardZone zone) const;

  /***************************************************************************
    函数名称：finish
    功    能：将当前真实终局交给 AdventureRun，一次性写回局外资源。
    输入参数：id：界面确认的场次。
    返 回 值：真实结算结果；未终局、错场次、停止或重复提交返回空。
    说    明：不生成奖励候选，不选择奖励；后续由应用调用 run 的
              OpenCards / ChooseCard，按照原有房间门禁推进。
   ***************************************************************************/
  std::optional<BattleSettlement> finish(battle::BattleId id);

  /***************************************************************************
    函数名称：cancel
    功    能：取消匹配的活跃战斗，清理 AdventureRun 会话及待执行行为。
    输入参数：id：取消的战斗编号。
    返 回 值：是否成功；成功时把真实 Core 停止更新加入消费队列。
    说    明：不写回战斗中 HP，不发奖；技术停止后也允许清理冒险会话。
              已停止时可能没有新的 Core 更新，不伪造帧、回执或事件。
   ***************************************************************************/
  bool cancel(battle::BattleId id);
  // 本地调试：把当前场次直接推进到胜利，并把真实更新放入消费队列。
  bool debugWin();

 private:
  /***************************************************************************
    函数名称：AcceptUpdate
    功    能：保存真实回执、较新快照、停止状态与消费队列。
    输入参数：update：来自本次权威冒险的更新。
    返 回 值：无。
    说    明：序号只向前推进，拒绝回执仍必须交给 UI；不自行结算。
   ***************************************************************************/
  void AcceptUpdate(battle::BattleUpdate update);

  AdventureRun& run_;
  battle::PlayerId player_;
  std::optional<battle::BattleId> battle_;
  std::uint64_t next_id_ = 1;
  battle::ClientSequence next_sequence_ = 1;
  bool open_ = false;
  bool stopped_ = false;
  std::optional<battle::BattleSnapshot> latest_;
  std::vector<battle::BattleUpdate> updates_;
};

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURE_BATTLE_CLIENT_H_
