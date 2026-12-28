/***************************************************************************
  文件名称：LocalBattleView.cpp
  功    能：实现将本地战斗客户端适配为战斗视图。
  调用关系：由接口适配模块编译，主要使用 TestContent 中的声明。
  说    明：对应 LocalBattleView.h 的接口，文件内辅助逻辑服务于将本地战斗客户端适配为战斗视图。
 ***************************************************************************/
#include "Integration/LocalBattleView.h"

#include <utility>
#include <variant>

#include "Integration/TestContent.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：LocalBattleView::LocalBattleView
  功    能：初始化 LocalBattleView 对象，接收内容、入场配置。
  输入参数：content：提供可信定义和规则的内容库；setup：本场战斗的入场配置。
  返 回 值：无。
  说    明：处理过程中调用 client_.start。
 ***************************************************************************/
LocalBattleView::LocalBattleView(const battle::ContentRegistry& content,
                                 const battle::BattleSetup& setup)
    : content_(content),
      client_(content, setup.players.empty() ? battle::PlayerId{}
                                             : setup.players.front().player) {
  if (setup.players.empty()) {
    start_error_ = "BattleSetup has no players";
    return;
  }
  const battle::BattleStartResult result = client_.start(setup);
  if (result.error) {
    start_error_ = "BattleSystem start failed: " +
                   std::to_string(static_cast<int>(*result.error));
    return;
  }
  started_ = true;
}

/***************************************************************************
  函数名称：LocalBattleView::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
battle::CommandId LocalBattleView::submit(battle::BattleViewStamp observed,
                                          battle::BattleCommand command) {
  return client_.submit(observed, std::move(command));
}

/***************************************************************************
  函数名称：LocalBattleView::latestSnapshot
  功    能：计算可选战斗快照中的最新快照。
  输入参数：无。
  返 回 值：战斗快照，通过 optional 表示结果是否存在。
  说    明：以 client_.latestSnapshot() 为依据。
 ***************************************************************************/
std::optional<battle::BattleSnapshot> LocalBattleView::latestSnapshot() const {
  return client_.latestSnapshot();
}

/***************************************************************************
  函数名称：LocalBattleView::pollUpdates
  功    能：计算战斗更新列表中的轮询更新。
  输入参数：无。
  返 回 值：战斗更新列表。
  说    明：以 client_.pollUpdates() 为依据。
 ***************************************************************************/
std::vector<battle::BattleUpdate> LocalBattleView::pollUpdates() {
  return client_.pollUpdates();
}

/***************************************************************************
  函数名称：LocalBattleView::BuildCardCache
  功    能：构造牌缓存。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 integration::TestCardSpecs、content_.findCard、integration::TestCardDamage。
 ***************************************************************************/
void LocalBattleView::BuildCardCache() const {
  if (cache_ready_) {
    return;
  }
  cache_ready_ = true;

  // 名称/说明/类型来自测试装配表，费用以内容注册表的定义为准。
  for (const auto& spec : integration::TestCardSpecs()) {
    const battle::CardDefinitionId definition{spec.id};
    const battle::CardDefinition* def = content_.findCard(definition);
    if (def == nullptr) {
      continue;
    }

    CardData data;
    data.name = spec.name;
    data.description = spec.description;
    data.type = spec.type;
    data.target = spec.target;
    data.cost = def->base.energyCost;
    data.damage = integration::TestCardDamage(spec.id);
    card_cache_[spec.id] = data;
  }
}

/***************************************************************************
  函数名称：LocalBattleView::FindCard
  功    能：按定义编号查询卡面。
  输入参数：definition：卡牌定义编号。
  返 回 值：借用的卡面数据指针，查找失败时返回 nullptr。
  说    明：由视图提供显示数据，调用方不接管指针。
 ***************************************************************************/
const CardData* LocalBattleView::FindCard(
    battle::CardDefinitionId definition) const {
  BuildCardCache();
  const auto it = card_cache_.find(static_cast<std::uint32_t>(definition));
  return it == card_cache_.end() ? nullptr : &it->second;
}

/***************************************************************************
  函数名称：LocalBattleView::EnemyName
  功    能：查询敌人的显示名称。
  输入参数：entity：参与本次结算的实体。
  返 回 值：对应实体的名称文本。
  说    明：由 LocalBattleView 提供，使用当前实例的状态。
 ***************************************************************************/
std::string LocalBattleView::EnemyName(battle::EntityId entity) const {
  return "敌人 " + std::to_string(static_cast<std::uint64_t>(entity));
}

}  // namespace cocosthespire
