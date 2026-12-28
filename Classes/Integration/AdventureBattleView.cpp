/***************************************************************************
  文件名称：AdventureBattleView.cpp
  功    能：实现将正式单机冒险客户端适配为战斗视图。
  调用关系：BattleScene 引用本文件的实现，
            主要使用 CardCatalog、EnemyDisplayInfo 中的声明。
  说    明：对应 AdventureBattleView.h 的接口，
            文件内辅助逻辑服务于将正式单机冒险客户端适配为战斗视图。
 ***************************************************************************/
#include "Integration/AdventureBattleView.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Content/CardCatalog.h"
#include "Integration/EnemyDisplayInfo.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：AdventureBattleView::AdventureBattleView
  功    能：初始化 AdventureBattleView 对象，接收客户端、阵容、observer。
  输入参数：client：客户端；lineup：阵容；observer：回调参数。
  返 回 值：无。
  说    明：处理过程中调用 client_.latestSnapshot、ResolveEnemyDisplayInfo、enemies_.emplace。
 ***************************************************************************/
AdventureBattleView::AdventureBattleView(
    cts::content::AdventureBattleClient& client,
    const std::vector<battle::EnemyDefinitionId>& lineup,
    std::function<void(const battle::BattleUpdate&)> observer)
    : client_(client), observer_(std::move(observer)) {
  const auto snapshot = client_.latestSnapshot();
  if (!snapshot) {
    return;
  }
  for (std::size_t i = 0; i < std::min(snapshot->enemies.size(), lineup.size());
       ++i) {
    const auto entity = snapshot->enemies[i].combatant.id;
    // 初始快照含沉睡/未唤出的实体；此处按原始槽绑定身份，不按存活者重编号。
    const auto info = ResolveEnemyDisplayInfo(lineup[i]);
    if (!info.name.empty()) {
      enemies_.emplace(entity, EnemyInfo{std::string(info.name), info.is_boss});
    }
  }
}

/***************************************************************************
  函数名称：AdventureBattleView::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
battle::CommandId AdventureBattleView::submit(battle::BattleViewStamp observed,
                                              battle::BattleCommand command) {
  return client_.submit(observed, std::move(command));
}

/***************************************************************************
  函数名称：AdventureBattleView::latestSnapshot
  功    能：计算可选战斗快照中的最新快照。
  输入参数：无。
  返 回 值：战斗快照，通过 optional 表示结果是否存在。
  说    明：以 client_.latestSnapshot() 为依据。
 ***************************************************************************/
std::optional<battle::BattleSnapshot> AdventureBattleView::latestSnapshot()
    const {
  return client_.latestSnapshot();
}

/***************************************************************************
  函数名称：AdventureBattleView::pollUpdates
  功    能：计算战斗更新列表中的轮询更新。
  输入参数：无。
  返 回 值：战斗更新列表。
  说    明：处理过程中调用 client_.pollUpdates、observer_。
 ***************************************************************************/
std::vector<battle::BattleUpdate> AdventureBattleView::pollUpdates() {
  auto updates = client_.pollUpdates();
  if (observer_)
    for (const auto& update : updates) observer_(update);
  return updates;
}

/***************************************************************************
  函数名称：AdventureBattleView::BuildCard
  功    能：从内容目录构造卡面显示数据。
  输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：缓存中的卡面数据指针，无法构造时返回 nullptr。
  说    明：处理过程中调用 cts::content::FindCardInfo、info->CanPlayForm、ToCardData。
 ***************************************************************************/
const CardData* AdventureBattleView::BuildCard(
    battle::CardDefinitionId definition, bool upgraded) const {
  const auto* info = cts::content::FindCardInfo(definition);
  if (info == nullptr || !info->CanPlayForm(upgraded)) {
    return nullptr;
  }
  CardData data = ToCardData(*info, upgraded);
  auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
  return &cache.emplace(data.definition_id, std::move(data)).first->second;
}

/***************************************************************************
  函数名称：AdventureBattleView::FindCard
  功    能：按定义编号查询卡面。
  输入参数：definition：卡牌定义编号。
  返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
  说    明：由视图提供显示数据，调用方不接管指针。
 ***************************************************************************/
const CardData* AdventureBattleView::FindCard(
    battle::CardDefinitionId definition) const {
  return FindCardForm(definition, false);
}

/***************************************************************************
  函数名称：AdventureBattleView::FindCardForm
  功    能：按定义编号查询指定形态的卡面。
  输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
  说    明：由视图提供显示数据，调用方不接管指针。
 ***************************************************************************/
const CardData* AdventureBattleView::FindCardForm(
    battle::CardDefinitionId definition, bool upgraded) const {
  const std::uint32_t key = static_cast<std::uint32_t>(definition);
  auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
  const auto found = cache.find(key);
  if (found != cache.end()) {
    return &found->second;
  }
  return BuildCard(definition, upgraded);
}

/***************************************************************************
  函数名称：AdventureBattleView::EnemyName
  功    能：查询敌人的显示名称。
  输入参数：entity：参与本次结算的实体。
  返 回 值：对应实体的名称文本。
  说    明：由 AdventureBattleView 提供，使用当前实例的状态。
 ***************************************************************************/
std::string AdventureBattleView::EnemyName(battle::EntityId entity) const {
  const auto it = enemies_.find(entity);
  return it == enemies_.end() ? "敌人" : it->second.name;
}

/***************************************************************************
  函数名称：AdventureBattleView::EnemyIsBoss
  功    能：敌人是否为首领。
  输入参数：entity：参与本次结算的实体；max_hp：生命上限。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IBattleViewClient::EnemyIsBoss。
 ***************************************************************************/
bool AdventureBattleView::EnemyIsBoss(battle::EntityId entity,
                                      int max_hp) const {
  const auto it = enemies_.find(entity);
  return it == enemies_.end() ? IBattleViewClient::EnemyIsBoss(entity, max_hp)
                              : it->second.is_boss;
}

/***************************************************************************
  函数名称：AdventureBattleView::PileCards
  功    能：取得牌堆卡牌。
  输入参数：zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：以 client_.pileCards(zone) 为依据。
 ***************************************************************************/
std::vector<battle::CardView> AdventureBattleView::PileCards(
    battle::CardZone zone) const {
  return client_.pileCards(zone);
}

}  // namespace cocosthespire
