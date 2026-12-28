/***************************************************************************
  文件名称：AdventureBattleClient.h
  功    能：声明用于将单人冒险的战斗操作适配为 IBattleClient 接口的接口和数据类型。
  调用关系：应用层持有 AdventureRun，战斗界面通过 IBattleClient 提交操作。
  说    明：借用现有冒险对象，客户端不能比冒险对象存活更久。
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
  功    能：分配本地命令ID与序号，转发开战、命令、取消与终局交接，缓存最近公开快照和未消费更新。
  说    明：run必须先构造、后销毁；适配器覆盖整个冒险的生命周期，不能每个BattleScene重新构造，
            也不能混用LocalBattleClient或直接调用run.Submit。
            联机由D使用AdventureRun另行适配。
 ***************************************************************************/
class AdventureBattleClient final : public battle::IBattleClient {
 public:
  /***************************************************************************
    函数名称：AdventureBattleClient
    功    能：绑定既有单人冒险及可信本地席位。
    输入参数：run：长期存活的冒险；player：本地玩家ID。
    返 回 值：无。
    说    明：必须在整局首次开战前构造；不自动开战。
   ***************************************************************************/
  AdventureBattleClient(AdventureRun& run, battle::PlayerId player);
  /***************************************************************************
    函数名称：AdventureBattleClient
    功    能：禁止复制构造 AdventureBattleClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  AdventureBattleClient(const AdventureBattleClient&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 AdventureBattleClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  AdventureBattleClient& operator=(const AdventureBattleClient&) = delete;

  /***************************************************************************
    函数名称：start
    功    能：由正式冒险按当前地图房间装配并启动真实战斗。
    输入参数：id：全局不复用的战斗编号；seed：本次可信战斗种子。
    返 回 值：原始开场结果；初始更新也进入pollUpdates队列。
    说    明：失败保留原快照和队列；成功或开场技术中止切换场次，重置命令编号和序号。上一场未提交或取消时不允许覆盖。
   ***************************************************************************/
  battle::BattleStartResult start(battle::BattleId id, std::uint64_t seed);

  /***************************************************************************
    函数名称：submit
    功    能：按界面所见的战斗版本提交操作。
    输入参数：observed：界面所见标记；command：待提交的战斗操作。
    返 回 值：本次提交的命令编号。
    说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
   ***************************************************************************/
  battle::CommandId submit(battle::BattleViewStamp observed,
                           battle::BattleCommand command) override;

  /***************************************************************************
    函数名称：latestSnapshot
    功    能：读取最近一次发布的战斗快照。
    输入参数：无。
    返 回 值：最新快照副本，尚无快照时为空。
    说    明：读取不消费更新队列。
   ***************************************************************************/
  std::optional<battle::BattleSnapshot> latestSnapshot() const override;
  /***************************************************************************
    函数名称：pollUpdates
    功    能：取出尚未消费的战斗更新。
    输入参数：无。
    返 回 值：按顺序排列的更新列表。
    说    明：取出后清空待消费队列。
   ***************************************************************************/
  std::vector<battle::BattleUpdate> pollUpdates() override;
  /***************************************************************************
    函数名称：pileCards
    功    能：取得牌堆卡牌。
    输入参数：zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：查询 AdventureBattleClient 当前保存的数据。
   ***************************************************************************/
  std::vector<battle::CardView> pileCards(battle::CardZone zone) const;

  /***************************************************************************
    函数名称：finish
    功    能：将当前真实终局交给AdventureRun，一次性写回局外资源。
    输入参数：id：界面确认的场次。
    返 回 值：真实结算结果；未终局、错场次、停止或重复提交返回空。
    说    明：不生成奖励候选，不选择奖励；后续由应用调用run的OpenCards/ChooseCard，
              按照原有房间门禁推进。
   ***************************************************************************/
  std::optional<BattleSettlement> finish(battle::BattleId id);

  /***************************************************************************
    函数名称：cancel
    功    能：取消匹配的活跃战斗，清理AdventureRun会话及待执行行为。
    输入参数：id：取消的战斗编号。
    返 回 值：是否成功；成功时把真实Core停止更新加入消费队列。
    说    明：不写回战斗中HP，不发奖；技术停止后也允许清理冒险会话。已停止时可能没有新的Core更新，
              不伪造帧、回执或事件。
   ***************************************************************************/
  bool cancel(battle::BattleId id);
  // 本地调试：把当前场次直接推进到胜利，并把真实更新放入消费队列。
  /***************************************************************************
    函数名称：debugWin
    功    能：调试胜利。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureBattleClient 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool debugWin();

 private:
  /***************************************************************************
    函数名称：AcceptUpdate
    功    能：保存真实回执、较新快照、停止状态与消费队列。
    输入参数：update：来自本次权威冒险的更新。
    返 回 值：无。
    说    明：序号只向前推进，拒绝回执仍必须交给UI；不自行结算。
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
