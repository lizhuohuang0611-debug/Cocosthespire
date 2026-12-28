/***************************************************************************
  文件名称：AdventureBattleView.h
  功    能：声明用于将正式单机冒险客户端适配为战斗视图的接口和数据类型。
  调用关系：单机战斗通过该视图访问 AdventureBattleClient，适配器读取卡面与敌人名称。
  说    明：借用现有客户端，缓存卡面数据，观察回调用于接收战斗更新。
 ***************************************************************************/
#pragma once

// 正式单机战斗视图：把 AdventureBattleClient 适配为界面使用的 IBattleViewClient。

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleViewClient.h"
#include "Content/AdventureBattleClient.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：AdventureBattleView
  功    能：为单机冒险提供卡面、敌人信息与战斗更新。
  说    明：借用 AdventureBattleClient，向界面适配器提供统一接口。
 ***************************************************************************/
class AdventureBattleView final : public IBattleViewClient {
 public:
  /***************************************************************************
    函数名称：AdventureBattleView
    功    能：初始化 AdventureBattleView 对象，接收客户端、阵容、observer。
    输入参数：client：客户端；lineup：阵容；observer：回调参数，默认为 {}。
    返 回 值：无。
    说    明：查询 AdventureBattleView 当前保存的数据。
   ***************************************************************************/
  AdventureBattleView(
      cts::content::AdventureBattleClient& client,
      const std::vector<battle::EnemyDefinitionId>& lineup,
      std::function<void(const battle::BattleUpdate&)> observer = {});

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
    函数名称：FindCardForm
    功    能：按定义编号查询指定形态的卡面。
    输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
    返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
    说    明：由视图提供显示数据，调用方不接管指针。
   ***************************************************************************/
  const CardData* FindCardForm(battle::CardDefinitionId definition,
                               bool upgraded) const override;
  /***************************************************************************
    函数名称：EnemyName
    功    能：查询敌人的显示名称。
    输入参数：entity：参与本次结算的实体。
    返 回 值：对应实体的名称文本。
    说    明：覆写基类的 EnemyName 接口。
   ***************************************************************************/
  std::string EnemyName(battle::EntityId entity) const override;
  /***************************************************************************
    函数名称：EnemyIsBoss
    功    能：敌人是否为首领。
    输入参数：entity：参与本次结算的实体；max_hp：生命上限。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：覆写基类的 EnemyIsBoss 接口。
   ***************************************************************************/
  bool EnemyIsBoss(battle::EntityId entity, int max_hp) const override;
  /***************************************************************************
    函数名称：PileCards
    功    能：取得牌堆卡牌。
    输入参数：zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：覆写基类的 PileCards 接口。
   ***************************************************************************/
  std::vector<battle::CardView> PileCards(battle::CardZone zone) const override;

 private:
  /***************************************************************************
    函数名称：BuildCard
    功    能：从内容目录构造卡面显示数据。
    输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
    返 回 值：缓存中的卡面数据指针，无法构造时返回 nullptr。
    说    明：查询 AdventureBattleView 当前保存的数据。
   ***************************************************************************/
  const CardData* BuildCard(battle::CardDefinitionId definition,
                            bool upgraded) const;

  cts::content::AdventureBattleClient& client_;
  std::function<void(const battle::BattleUpdate&)> observer_;
  mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
  mutable std::unordered_map<std::uint32_t, CardData> upgraded_card_cache_;
  /***************************************************************************
    类型名称：EnemyInfo
    功    能：保存敌人信息相关的名称、是否为首领。
    说    明：包含 name、is_boss 字段。
   ***************************************************************************/
  struct EnemyInfo {
    std::string name;
    bool is_boss;
  };
  std::unordered_map<battle::EntityId, EnemyInfo> enemies_;
};

}  // namespace cocosthespire
