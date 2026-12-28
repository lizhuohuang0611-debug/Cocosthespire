/***************************************************************************
  文件名称：MockBattleClient.h
  功    能：声明用于将模拟战斗封装为战斗客户端接口的接口和数据类型。
  调用关系：BattleScene 引用本文件的声明，
            主要使用 BattleApi、GameTypes、IBattleViewClient 中的声明。
  说    明：具体实现位于 MockBattleClient.cpp，调用方通过本文件使用模拟实现接口。
 ***************************************************************************/
#pragma once


#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/BattleApi.h"
#include "Common/GameTypes.h"
#include "Common/IBattleViewClient.h"
#include "Mock/MockBattleFacade.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：MockBattleClient
  功    能：将模拟战斗封装为战斗客户端接口。
  说    明：继承 IBattleViewClient，
            实现 submit、latestSnapshot、pollUpdates。
 ***************************************************************************/
class MockBattleClient : public IBattleViewClient {
 public:
  /***************************************************************************
    函数名称：MockBattleClient
    功    能：初始化 MockBattleClient 对象，接收节点类型、牌组、玩家生命值。
    输入参数：node_type：地图节点类型；deck：玩家永久牌组；player_hp：玩家当前生命值；
              player_max_hp：玩家生命上限。
    返 回 值：无。
    说    明：查询 MockBattleClient 当前保存的数据。
   ***************************************************************************/
  MockBattleClient(NodeType node_type, const std::vector<CardData>& deck,
                   int player_hp, int player_max_hp);

  /***************************************************************************
    函数名称：submit
    功    能：按界面所见的战斗版本提交操作。
    输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
    返 回 值：本次提交的命令编号。
    说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
   ***************************************************************************/
  battle::CommandId submit(battle::BattleViewStamp observed,
                           battle::BattleCommand command) override;
  /***************************************************************************
    函数名称：latestSnapshot
    功    能：计算可选战斗快照中的最新快照。
    输入参数：无。
    返 回 值：战斗快照，未取得结果时为空。
    说    明：覆写基类的 latestSnapshot 接口。
   ***************************************************************************/
  std::optional<battle::BattleSnapshot> latestSnapshot() const override;
  /***************************************************************************
    函数名称：pollUpdates
    功    能：计算战斗更新列表中的轮询更新。
    输入参数：无。
    返 回 值：战斗更新列表。
    说    明：覆写基类的 pollUpdates 接口。
   ***************************************************************************/
  std::vector<battle::BattleUpdate> pollUpdates() override;

  // 契约中的 CardView 只有 definition id，卡面文本由内容层提供；
  // 原型期用这张表按定义 id 反查卡牌数据。
  /***************************************************************************
    函数名称：FindCard
    功    能：从模拟卡牌表中按定义编号查询卡面。
    输入参数：definition：卡牌定义编号。
    返 回 值：卡面数据指针，未找到时返回 nullptr。
    说    明：查询 MockBattleClient 当前保存的数据。
   ***************************************************************************/
  const CardData* FindCard(battle::CardDefinitionId definition) const;
  /***************************************************************************
    函数名称：EnemyName
    功    能：取得敌人名称。
    输入参数：entity：参与本次结算的实体。
    返 回 值：敌人名称对应的文本。
    说    明：查询 MockBattleClient 当前保存的数据。
   ***************************************************************************/
  std::string EnemyName(battle::EntityId entity) const;

 private:
  /***************************************************************************
    函数名称：RefreshSnapshot
    功    能：刷新快照。
    输入参数：无。
    返 回 值：无。
    说    明：由 MockBattleClient 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshSnapshot();
  /***************************************************************************
    函数名称：MakeResult
    功    能：计算命令回执中的构造结果。
    输入参数：state：命令状态的当前状态；error：错误信息的输出位置。
    返 回 值：命令的受理状态及错误信息。
    说    明：由 MockBattleClient 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  battle::CommandResult MakeResult(battle::CommandState state,
                                   battle::CommandError error);

  std::unique_ptr<MockBattleFacade> core_;
  std::vector<battle::BattleUpdate> pending_;

  battle::BattleId battle_id_{1};
  battle::BattleVersion version_ = 1;
  battle::EventSequence sequence_ = 0;
  battle::CommandId next_command_{1};
  battle::ClientSequence client_sequence_ = 0;

  std::optional<battle::BattleSnapshot> snapshot_;
  std::vector<CardData> hand_cards_;
  std::unordered_map<std::uint64_t, std::string> enemy_names_;
};

}  // namespace cocosthespire
