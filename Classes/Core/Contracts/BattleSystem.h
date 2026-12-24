/***************************************************************************
  文件名称：BattleSystem.h
  功    能：声明房主统一战斗入口及客户端适配器接口。
  调用关系：本地适配器或 D 在房主线程调用；C 依赖 IBattleClient。
  说    明：隐藏内部状态、执行器及内容装配；不依赖引擎、TCP 或线程。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_SYSTEM_H_

#include <memory>
#include <optional>
#include <vector>

#include "Core/Contracts/BattleProtocol.h"

namespace cts::battle {

// 只由房主结算读取，不能通过客户端命令提供或重复领取。
struct KillReward {
  int maxHp = 0;
  int nextEnergy = 0;
  int nextDraw = 0;
  int extraCardGroups = 0;
};

/***************************************************************************
  类型名称：BattleSystem
  功    能：持有单场权威状态，验证命令并返回结算点快照与回执。
  说    明：不可复制；注册表及其内容对象必须比 BattleSystem 活得更久。
            同一实例串行调用，不允许网络线程直接并发写入。
 ***************************************************************************/
class BattleSystem {
 public:
  /***************************************************************************
    函数名称：BattleSystem / ~BattleSystem
    功    能：绑定可信内容库；析构时释放当前战斗和待执行行为。
    输入参数：content：只读注册表。
    返 回 值：无。
    说    明：Session 定义在 cpp 中，不向 C/D 暴露内部实现。
   ***************************************************************************/
  explicit BattleSystem(const ContentRegistry& content);
  ~BattleSystem();
  BattleSystem(const BattleSystem&) = delete;
  BattleSystem& operator=(const BattleSystem&) = delete;

  /***************************************************************************
    函数名称：start
    功    能：校验可信入场配置，建立实体、实例、随机流和首轮。
    输入参数：setup：房主应用提供的入场记录。
    返 回 值：配置错误，或包含初始快照/停止原因的更新。
    说    明：不覆盖活跃战斗；同一实例不复用已开场的 BattleId。
   ***************************************************************************/
  BattleStartResult start(const BattleSetup& setup);

  /***************************************************************************
    函数名称：submit
    功    能：检查身份、战斗、去重及序号，再推进真实核心。
    输入参数：authenticatedPlayer：房主认证身份；envelope：客户端命令。
    返 回 值：本命令及可能完成的原等待命令回执、可选状态帧。
    说    明：同轮旧版本按实时状态检查；重传不重新执行。
   ***************************************************************************/
  BattleUpdate submit(PlayerId authenticatedPlayer,
                      const CommandEnvelope& envelope);

  /***************************************************************************
    函数名称：snapshot
    功    能：返回最近发布的权威快照副本。
    输入参数：无。
    返 回 值：BattleSnapshot。
    说    明：没有已发布帧时抛出 logic_error；不泄露抽牌顺序或 RNG。
   ***************************************************************************/
  BattleSnapshot snapshot() const;
  KillReward killReward(PlayerId player) const;
  int escapedGold(BattleId battle, PlayerId player) const;
  bool spentLizardTail(PlayerId player) const;
  void debugAddGold(BattleId battle, PlayerId player, int amount);
  /***************************************************************************
    函数名称：debugWin
    功    能：调试用：直接把当前场次推进到胜利终局。
    输入参数：battle：当前场次。
    返 回 值：包含胜利帧的更新；非当前场次或已结束时为空。
    说    明：仅由本地调试快捷键调用，不改变正常命令校验。
   ***************************************************************************/
  BattleUpdate debugWin(BattleId battle);

  /***************************************************************************
    函数名称：pileCards
    功    能：读取指定席位某个牌堆的卡牌内容（按定义排序，不暴露真实顺序）。
    输入参数：player：席位；zone：牌区。
    返 回 值：卡牌视图列表；无已发布帧、无席位或牌区不支持时为空。
   ***************************************************************************/
  std::vector<CardView> pileCards(PlayerId player, CardZone zone) const;

  /***************************************************************************
    函数名称：abort
    功    能：中止匹配的活跃战斗，清除等待并中断原命令。
    输入参数：battle：场次；reason：房主指定的技术停止原因。
    返 回 值：停止更新；场次不匹配或已结束时为空更新。
    说    明：不将房间中止误判为游戏失败。
   ***************************************************************************/
  BattleUpdate abort(BattleId battle, BattleStopReason reason);

 private:
  struct Session;
  const ContentRegistry& content_;
  std::unique_ptr<Session> session_;
  std::vector<BattleId> used_battles_;
  std::optional<std::uint64_t> private_monster_salt_;
};

/***************************************************************************
  类型名称：IBattleClient
  功    能：统一 C 的本地及远程战斗客户端接口。
  说    明：具体适配器、命令编号分配和消息队列由后续集成实现。
 ***************************************************************************/
class IBattleClient {
 public:
  virtual ~IBattleClient() = default;
  /***************************************************************************
    函数名称：submit
    功    能：提交客户端所见版本及操作。
    输入参数：observed、command。
    返 回 值：客户端生成的 CommandId。
    说    明：接受命令不代表已结算；通过 pollUpdates 获取回执。
   ***************************************************************************/
  virtual CommandId submit(BattleViewStamp observed, BattleCommand command) = 0;
  /***************************************************************************
    函数名称：latestSnapshot / pollUpdates
    功    能：取得最近快照和尚未消费的更新。
    输入参数：无。
    返 回 值：可选快照或更新列表。
    说    明：初始帧之前没有快照。
   ***************************************************************************/
  virtual std::optional<BattleSnapshot> latestSnapshot() const = 0;
  virtual std::vector<BattleUpdate> pollUpdates() = 0;
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_BATTLE_SYSTEM_H_
