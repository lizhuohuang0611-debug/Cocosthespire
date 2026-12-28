/***************************************************************************
  文件名称：LocalBattleView.h
  功    能：声明用于将本地战斗客户端适配为战斗视图的接口和数据类型。
  调用关系：供接口适配模块引用，主要使用 IBattleViewClient、LocalBattleClient 中的声明。
  说    明：具体实现位于 LocalBattleView.cpp，调用方通过本文件使用接口适配接口。
 ***************************************************************************/
#pragma once

// 真实单机客户端：包装 A 的 LocalBattleClient，提供界面所需的卡面文本与敌人名称。

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleViewClient.h"
#include "Core/Contracts/LocalBattleClient.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：LocalBattleView
  功    能：为本地战斗提供卡牌及敌人展示数据。
  说    明：通过 LocalBattleClient 提交命令，视图侧维护卡牌缓存。
 ***************************************************************************/
class LocalBattleView final : public IBattleViewClient {
 public:
  /***************************************************************************
    函数名称：LocalBattleView
    功    能：初始化 LocalBattleView 对象，接收内容、入场配置。
    输入参数：content：提供可信定义和规则的内容库；setup：本场战斗的入场配置。
    返 回 值：无。
    说    明：查询 LocalBattleView 当前保存的数据。
   ***************************************************************************/
  LocalBattleView(const battle::ContentRegistry& content,
                  const battle::BattleSetup& setup);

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

  /***************************************************************************
    函数名称：FindCard
    功    能：按定义编号查询卡面。
    输入参数：definition：卡牌定义编号。
    返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
    说    明：由视图提供显示数据，调用方不接管指针。
   ***************************************************************************/
  const CardData* FindCard(battle::CardDefinitionId definition) const override;
  /***************************************************************************
    函数名称：EnemyName
    功    能：查询敌人的显示名称。
    输入参数：entity：参与本次结算的实体。
    返 回 值：对应实体的名称文本。
    说    明：覆写基类的 EnemyName 接口。
   ***************************************************************************/
  std::string EnemyName(battle::EntityId entity) const override;

  /***************************************************************************
    函数名称：started
    功    能：计算标志中的读取开始。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 started_。
   ***************************************************************************/
  bool started() const { return started_; }
  /***************************************************************************
    函数名称：start_error
    功    能：读取开始错误。
    输入参数：无。
    返 回 值：开始错误对应的文本的引用。
    说    明：直接访问成员 start_error_。
   ***************************************************************************/
  const std::string& start_error() const { return start_error_; }

 private:
  /***************************************************************************
    函数名称：BuildCardCache
    功    能：构造牌缓存。
    输入参数：无。
    返 回 值：无。
    说    明：查询 LocalBattleView 当前保存的数据。
   ***************************************************************************/
  void BuildCardCache() const;

  const battle::ContentRegistry& content_;
  battle::LocalBattleClient client_;
  bool started_ = false;
  std::string start_error_;
  mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
  mutable bool cache_ready_ = false;
};

}  // namespace cocosthespire
