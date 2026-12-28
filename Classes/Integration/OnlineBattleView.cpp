/***************************************************************************
  文件名称：OnlineBattleView.cpp
  功    能：实现将联机客户端适配为战斗视图。
  调用关系：BattleScene、ContentNetworkTests、OnlineLobbyTests 引用本文件的实现，
            主要使用 CardCatalog、EnemyDisplayInfo、OnlineBattleClient 中的声明。
  说    明：对应 OnlineBattleView.h 的接口，文件内辅助逻辑服务于将联机客户端适配为战斗视图。
 ***************************************************************************/
#include "Integration/OnlineBattleView.h"

#include <string>
#include <utility>

#include "Content/CardCatalog.h"
#include "Integration/EnemyDisplayInfo.h"
#include "Network/OnlineBattleClient.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：OnlineBattleView::OnlineBattleView
  功    能：初始化 OnlineBattleView 对象，接收客户端。
  输入参数：client：客户端。
  返 回 值：无。
  说    明：由 OnlineBattleView 提供，使用当前实例的状态。
 ***************************************************************************/
OnlineBattleView::OnlineBattleView(battle::IBattleClient& client)
    : client_(client),
      online_client_(
          dynamic_cast<const cts::network::OnlineBattleClient*>(&client)) {}

/***************************************************************************
  函数名称：OnlineBattleView::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
battle::CommandId OnlineBattleView::submit(battle::BattleViewStamp observed,
                                           battle::BattleCommand command) {
  return client_.submit(observed, std::move(command));
}

/***************************************************************************
  函数名称：OnlineBattleView::latestSnapshot
  功    能：计算可选战斗快照中的最新快照。
  输入参数：无。
  返 回 值：战斗快照，通过 optional 表示结果是否存在。
  说    明：以 client_.latestSnapshot() 为依据。
 ***************************************************************************/
std::optional<battle::BattleSnapshot> OnlineBattleView::latestSnapshot() const {
  return client_.latestSnapshot();
}

/***************************************************************************
  函数名称：OnlineBattleView::pollUpdates
  功    能：计算战斗更新列表中的轮询更新。
  输入参数：无。
  返 回 值：战斗更新列表。
  说    明：以 client_.pollUpdates() 为依据。
 ***************************************************************************/
std::vector<battle::BattleUpdate> OnlineBattleView::pollUpdates() {
  return client_.pollUpdates();
}

/***************************************************************************
  函数名称：OnlineBattleView::PileCards
  功    能：取得牌堆卡牌。
  输入参数：zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 online_client_->PileCards。
 ***************************************************************************/
std::vector<battle::CardView> OnlineBattleView::PileCards(
    battle::CardZone zone) const {
  return online_client_ ? online_client_->PileCards(zone)
                        : std::vector<battle::CardView>{};
}

/***************************************************************************
  函数名称：OnlineBattleView::BuildCard
  功    能：从内容目录构造卡面显示数据。
  输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：缓存中的卡面数据指针，无法构造时返回 nullptr。
  说    明：处理过程中调用 cts::content::FindCardInfo、info->CanPlayForm、ToCardData。
 ***************************************************************************/
const CardData* OnlineBattleView::BuildCard(battle::CardDefinitionId definition,
                                            bool upgraded) const {
  const auto* info = cts::content::FindCardInfo(definition);
  if (info == nullptr || !info->CanPlayForm(upgraded)) {
    return nullptr;
  }
  CardData data = ToCardData(*info, upgraded);
  auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
  return &cache.emplace(data.definition_id, std::move(data)).first->second;
}

/***************************************************************************
  函数名称：OnlineBattleView::FindCard
  功    能：按定义编号查询卡面。
  输入参数：definition：卡牌定义编号。
  返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
  说    明：由视图提供显示数据，调用方不接管指针。
 ***************************************************************************/
const CardData* OnlineBattleView::FindCard(
    battle::CardDefinitionId definition) const {
  return FindCardForm(definition, false);
}

/***************************************************************************
  函数名称：OnlineBattleView::FindCardForm
  功    能：按定义编号查询指定形态的卡面。
  输入参数：definition：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
  说    明：由视图提供显示数据，调用方不接管指针。
 ***************************************************************************/
const CardData* OnlineBattleView::FindCardForm(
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
  函数名称：OnlineBattleView::EnemyName
  功    能：查询敌人的显示名称。
  输入参数：entity：参与本次结算的实体。
  返 回 值：对应实体的名称文本。
  说    明：处理过程中调用 client_.latestSnapshot、online_client_->EnemyDefinitionAt、ResolveEnemyDisplayInfo。
 ***************************************************************************/
std::string OnlineBattleView::EnemyName(battle::EntityId entity) const {
  const auto snapshot = client_.latestSnapshot();
  if (snapshot) {
    for (std::size_t i = 0; i < snapshot->enemies.size(); ++i) {
      if (snapshot->enemies[i].combatant.id == entity) {
        // 快照保留所有遭遇位置，包括休眠召唤物和已死亡敌人。
        if (online_client_ != nullptr) {
          const auto definition =
              online_client_->EnemyDefinitionAt(snapshot->stamp.battle, i);
          if (definition) {
            const auto info = ResolveEnemyDisplayInfo(*definition);
            if (!info.name.empty()) {
              return std::string(info.name);
            }
          }
        }
        return "敌人 " + std::to_string(i + 1);
      }
    }
  }
  return "敌人";
}

}  // namespace cocosthespire
