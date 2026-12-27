/***************************************************************************
  文件名称：GameState.h
  功    能：保存跨战斗的角色 HP、永久牌组、遗物及入场/奖励交接。
  调用关系：可信应用装配层和 C 冒险流程调用；不可由网络包直接写入。
  说    明：本阶段为内存冒险状态，不负责地图生成、奖励抽样或存档编码。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_GAME_STATE_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_GAME_STATE_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "Core/Contracts/BattleProtocol.h"

namespace cts::battle {

/***************************************************************************
  类型名称：GameState
  功    能：提供独立于战斗牌区的永久冒险状态和一次性结算入口。
  说    明：每次进战前保存入场数据；仅接受可信房主的最终快照。
            本地状态由应用持有；网络客户端不能提交任意快照作结算。
 ***************************************************************************/
class GameState {
 public:
  /***************************************************************************
    函数名称：GameState
    功    能：从可信冒险记录创建永久状态。
    输入参数：content：整场有效的内容库；players：入场角色列表。
    返 回 值：无。
    说    明：未知内容、重复席位或非法 HP 抛 invalid_argument。
   ***************************************************************************/
  GameState(const ContentRegistry& content, std::vector<PlayerSetup> players);
  GameState(const GameState&) = delete;
  GameState& operator=(const GameState&) = delete;

  /***************************************************************************
    函数名称：beginBattle
    功    能：生成唯一 BattleId 的可信配置并记录正在进行的场次。
    输入参数：battle、seed、encounter。
    返 回 值：可选 BattleSetup；非法场次、全灭后或活跃战斗时为空。
    说    明：调用者随后执行 core.start；开场失败须调用 cancelBattle。
   ***************************************************************************/
  std::optional<BattleSetup> beginBattle(
      BattleId battle, std::uint64_t seed,
      const std::vector<EnemyDefinitionId>& encounter,
      bool enemyHitsAllPlayers = false);

  /***************************************************************************
    函数名称：applyTerminal
    功    能：提交与入场场次匹配的最终胜负快照，更新角色生命值。
    输入参数：snapshot：来自真实房主的权威终局，而非客户端构造值。
    返 回 值：本次成功提交为 true；重复或非法结果为 false。
    说    明：永久牌组和遗物不会被战斗中死亡、弃置或消耗修改。
   ***************************************************************************/
  bool applyTerminal(const BattleSnapshot& snapshot);
  // 可信结算方声明各席可用的奖励组数，组号从 0 开始；未列出的席位无奖励。
  bool applyTerminal(const BattleSnapshot& snapshot,
                     const std::map<PlayerId, std::size_t>& cardRewardGroups);

  /***************************************************************************
    函数名称：cancelBattle
    功    能：取消当前未提交战斗，保留战斗前的永久状态。
    输入参数：battle：匹配的活跃场次。
    返 回 值：已取消为 true。
    说    明：用于开场失败和房间中止；旧 BattleId 不可复用。
   ***************************************************************************/
  bool cancelBattle(BattleId battle);

  /***************************************************************************
    函数名称：chooseCardReward
    功    能：对最近一次胜利的指定席位应用一次可信奖励选择。
    输入参数：battle、player、offers：可信应用生成的候选；selected：下标或跳过。
    返 回 值：成功登记选择为 true。
    说    明：候选生成属于 C/B；不允许网络端自行提供 offers。
              每个已授权的奖励组至多一次；旧入口对应第 0 组，新战斗使旧奖励失效。
   ***************************************************************************/
  bool chooseCardReward(BattleId battle, PlayerId player,
                        const std::vector<DeckEntry>& offers,
                        std::optional<std::size_t> selected);
  bool chooseCardReward(BattleId battle, PlayerId player, std::size_t group,
                        const std::vector<DeckEntry>& offers,
                        std::optional<std::size_t> selected);

  /***************************************************************************
    函数名称：players
    功    能：读取永久冒险记录副本（亦可作为外部存档数据）。
    输入参数：无。
    返 回 值：PlayerSetup 列表。
    说    明：未结算的战斗不改变本记录；磁盘存档和地图进度另由应用管理。
   ***************************************************************************/
  std::vector<PlayerSetup> players() const;

 private:
  const ContentRegistry& content_;
  std::vector<PlayerSetup> players_;
  std::set<BattleId> used_;
  std::optional<BattleId> active_;
  std::optional<BattleId> reward_battle_;
  std::map<PlayerId, std::size_t> card_reward_groups_;
  std::map<PlayerId, std::set<std::size_t>> rewarded_;
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_GAME_STATE_H_
