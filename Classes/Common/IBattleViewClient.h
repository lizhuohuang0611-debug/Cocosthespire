/***************************************************************************
  文件名称：IBattleViewClient.h
  功    能：声明用于扩展战斗客户端的卡面与敌人名称查询接口的接口和数据类型。
  调用关系：BattleFacadeAdapter 调用视图客户端，单机和联机视图分别提供对应实现。
  说    明：在 IBattleClient 基础上增加牌面、敌人及牌区查询。
 ***************************************************************************/
#pragma once


#include <string>
#include <vector>

#include "Common/BattleApi.h"
#include "Common/GameTypes.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：IBattleViewClient
  功    能：为 IBattleClient 补充界面所需的内容查询。
  说    明：具体视图实现负责从各自的客户端和目录取得显示数据。
 ***************************************************************************/
class IBattleViewClient : public battle::IBattleClient {
 public:
  /***************************************************************************
    函数名称：FindCard
    功    能：按定义编号查询卡面。
    输入参数：definition：卡牌定义编号。
    返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
    说    明：由视图提供显示数据，调用方不接管指针。
   ***************************************************************************/
  virtual const CardData* FindCard(
      battle::CardDefinitionId definition) const = 0;
  /***************************************************************************
    函数名称：FindCardForm
    功    能：按定义编号查询指定形态的卡面。
    输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
    返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
    说    明：默认实现忽略升级标记并调用 FindCard，具体视图可覆写。
   ***************************************************************************/
  virtual const CardData* FindCardForm(battle::CardDefinitionId definition,
                                       bool upgraded) const {
    (void)upgraded;
    return FindCard(definition);
  }
  /***************************************************************************
    函数名称：EnemyName
    功    能：查询敌人的显示名称。
    输入参数：entity：参与本次结算的实体。
    返 回 值：对应实体的名称文本。
    说    明：纯虚接口，具体行为由派生类提供。
   ***************************************************************************/
  virtual std::string EnemyName(battle::EntityId entity) const = 0;
  /***************************************************************************
    函数名称：EnemyIsBoss
    功    能：判断敌人是否按首领展示。
    输入参数：未命名参数：实体编号；max_hp：生命上限。
    返 回 值：生命上限至少为 100 时为 true。
    说    明：默认判断依据生命上限，具体视图可覆写。
   ***************************************************************************/
  virtual bool EnemyIsBoss(battle::EntityId, int max_hp) const {
    return max_hp >= 100;
  }
  /***************************************************************************
    函数名称：PileCards
    功    能：取得牌堆卡牌。
    输入参数：zone：指定的牌区。
    返 回 值：卡牌控件列表。
    说    明：由 IBattleViewClient 提供，使用当前实例的状态。
   ***************************************************************************/
  virtual std::vector<battle::CardView> PileCards(battle::CardZone zone) const {
    (void)zone;
    return {};
  }
};

}  // namespace cocosthespire
