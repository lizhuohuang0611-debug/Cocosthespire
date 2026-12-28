/***************************************************************************
  文件名称：OnlineBattleView.h
  功    能：声明用于将联机客户端适配为战斗视图的接口和数据类型。
  调用关系：BattleScene 将该视图交给 BattleFacadeAdapter，视图借用房主或访客战斗客户端。
  说    明：客户端归联机大厅管理，关闭会话后不得继续读取快照。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_
#define COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_

#include <cstdint>
#include <string>
#include <unordered_map>

#include "Common/IBattleViewClient.h"

namespace cts::network {
class OnlineBattleClient;
}

namespace cocosthespire {

/***************************************************************************
  类型名称：OnlineBattleView
  功    能：让联机客户端提供统一战斗视图。
  说    明：实现 IBattleViewClient，借用网络客户端，缓存普通和升级卡面。
 ***************************************************************************/
class OnlineBattleView final : public IBattleViewClient {
 public:
  /***************************************************************************
    函数名称：OnlineBattleView
    功    能：初始化 OnlineBattleView 对象，接收客户端。
    输入参数：client：客户端。
    返 回 值：无。
    说    明：由 OnlineBattleView 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit OnlineBattleView(battle::IBattleClient& client);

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
    函数名称：PileCards
    功    能：取得牌堆卡牌。
    输入参数：zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：覆写基类的 PileCards 接口。
   ***************************************************************************/
  std::vector<battle::CardView> PileCards(battle::CardZone zone) const override;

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

 private:
  /***************************************************************************
    函数名称：BuildCard
    功    能：从内容目录构造卡面显示数据。
    输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
    返 回 值：缓存中的卡面数据指针，无法构造时返回 nullptr。
    说    明：查询 OnlineBattleView 当前保存的数据。
   ***************************************************************************/
  const CardData* BuildCard(battle::CardDefinitionId definition,
                            bool upgraded) const;

  battle::IBattleClient& client_;
  const cts::network::OnlineBattleClient* online_client_;
  mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
  mutable std::unordered_map<std::uint32_t, CardData> upgraded_card_cache_;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_
