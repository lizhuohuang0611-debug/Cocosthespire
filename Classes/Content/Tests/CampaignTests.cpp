/***************************************************************************
  文件名称：CampaignTests.cpp
  功    能：验证Campaign相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureRun、AdventureSave、Dragon 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"
#include "Content/Dragon.h"
#include "Content/Events/EventBenefits.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr PlayerId a{1}, b{2};
constexpr BattleId first{1}, second{2}, third{3};
const AdventureSeat warrior{a, kIroncladCharacter};

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：FirstPick
  功    能：组织首个选择的均匀索引。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct FirstPick final : DecisionRandom {
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：n：32 位无符号整数参数。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t n) override {
    Check(n > 0, "空候选不应抽取");
    return 0;
  }
};

/***************************************************************************
  函数名称：Map
  功    能：获取地图信息。
  输入参数：stage：当前章节；types：允许的类型；boss：当前首领，默认为 StageBoss::Taotie。
  返 回 值：本章地图及房间连接关系。
  说    明：供Campaign相关用例使用。
 ***************************************************************************/
StageMap Map(int stage, std::initializer_list<RoomType> types,
             StageBoss boss = StageBoss::Taotie) {
  StageMap map;
  map.stage = stage;
  map.boss = boss;
  for (auto type : types) {
    const auto i = map.nodes.size();
    if (i) map.nodes.back().next.push_back(i);
    map.nodes.push_back({1, static_cast<int>(i + 1), type, {}});
  }
  return map;
}

// 压测构筑仅为稳定复现交易、奖励和转阶段；每一击都由正式的打击+结算。
/***************************************************************************
  函数名称：Fixture
  功    能：取得测试环境。
  输入参数：player：玩家身份；hp：当前生命值，默认为 600。
  返 回 值：冒险席位。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
AdventureSeat Fixture(PlayerId player, int hp = 600) {
  AncientResult initial{
      ancient::C01,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 1), true}), hp,
      600};
  initial.goldBonus = 150;
  return {player, kIroncladCharacter, initial};
}

/***************************************************************************
  函数名称：Win
  功    能：胜利。
  输入参数：run：所属的冒险会话。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void Win(AdventureRun& run) {
  std::map<PlayerId, ClientSequence> seq;
  for (int i = 0; i < 500; ++i) {
    const auto s = run.Snapshot();
    if (s.outcome) {
      Check(
          *s.outcome == BattleOutcome::Victory && run.Finish() && !run.Finish(),
          "真实战斗胜利应只提交一次");
      return;
    }
    const auto seat =
        std::find_if(s.players.begin(), s.players.end(),
                     [](const auto& p) { return p.combatant.hp && !p.ready; });
    const auto enemy =
        std::find_if(s.enemies.begin(), s.enemies.end(),
                     [](const auto& e) { return e.combatant.hp > 0; });
    Check(seat != s.players.end() && enemy != s.enemies.end(),
          "缺少攻击者或目标");
    BattleCommand cmd = EndTurnCommand{};
    for (const auto& card : seat->hand) {
      if (card.definition == CardId(CardPool::Ironclad, 1) &&
          card.energyCost <= seat->energy) {
        cmd = PlayCardCommand{card.id, {enemy->combatant.id}};
        break;
      }
    }
    const auto n = ++seq[seat->player];
    const auto u =
        run.Submit(seat->player, {s.stamp, seat->player, CommandId{n}, n, cmd});
    Check(u.frame && !u.stopped &&
              u.results.front().state == CommandState::Resolved,
          "出牌或结束回合失败");
  }
  throw std::runtime_error("战斗步数超限");
}

/***************************************************************************
  函数名称：Skip
  功    能：跳过。
  输入参数：run：所属的冒险会话；battle：战斗场次；player：玩家身份。
  返 回 值：无。
  说    明：处理过程中调用 Check、run.OpenCards、run.ChooseCard。
 ***************************************************************************/
void Skip(AdventureRun& run, BattleId battle, PlayerId player) {
  FirstPick random;
  Check(run.OpenCards(battle, player, random) &&
            run.ChooseCard(battle, player, std::nullopt) &&
            !run.ChooseCard(battle, player, std::nullopt),
        "战后选牌重复确认");
}

/***************************************************************************
  函数名称：CheckTransactions
  功    能：验证交易的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Fixture、Map、Check。
 ***************************************************************************/
void CheckTransactions() {
  AdventureRun run({Fixture(a, 510), Fixture(b)},
                   Map(1, {RoomType::Shop, RoomType::Monster}), 97);
  Check(!run.Stock(a) && run.Enter(0), "未到商店不应有库存");
  const auto stock = run.Stock(a).value();
  const auto original = run.Resources().Players()[0];
  constexpr std::size_t potion_index = 0;
  Check(stock.cards.size() == 6 && stock.potions.size() == 3 &&
            !run.BuyCard(a, 2, 0, 0) && !run.BuyPotion(a, 1, 0, 0, 0) &&
            !run.BuyCard(a, 1, 0, 6) &&
            run.Resources().Players()[0].gold == original.gold,
        "非法商店操作扣款");
  const auto cheapest = std::min_element(
      stock.cards.begin(), stock.cards.end(),
      [](const auto& x, const auto& y) { return x.price < y.price; });
  const auto index = static_cast<std::size_t>(cheapest - stock.cards.begin());
  Check(run.BuyCard(a, 1, 0, index) && !run.BuyCard(a, 1, 0, index) &&
            run.BuyPotion(a, 1, 0, potion_index) &&
            !run.BuyPotion(a, 1, 0, potion_index),
        "同一商品重复购买");
  Check(run.Enter(0) && run.Stock(a)->cards[index].sold &&
            run.Stock(a)->potions[potion_index].sold &&
            !run.Stock(b)->cards[index].sold &&
            !run.Stock(b)->potions[potion_index].sold &&
            run.Resources().Players()[0].gold ==
                original.gold - cheapest->price -
                    stock.potions[potion_index].price &&
            run.Resources().Players()[1].gold == 249 &&
            run.Resources().Players()[0].deck.size() == 11,
        "售罄、价格或个人库存错误");
  AdventureRun restored(run.Checkpoint().value());
  Check(!restored.BuyCard(a, 1, 0, index) &&
            !restored.BuyPotion(a, 1, 0, potion_index) &&
            restored.Resources().Assets(a)->potions.held() ==
                std::vector<PotionId>{stock.potions[potion_index].potion} &&
            restored.Resources().Assets(b)->potions.held().empty(),
        "房间检查点重复发货或未保留药水库存");
  Check(restored.Enter(1) && !restored.Stock(a) &&
            !restored.BuyPotion(a, 1, 0, 1),
        "离店仍可购买");
}

/***************************************************************************
  函数名称：CheckFullPotionPurchase
  功    能：验证已满药水购买的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Fixture、Map、Check。
 ***************************************************************************/
void CheckFullPotionPurchase() {
  auto seat = Fixture(a, 510);
  seat.ancient->potionRequest = Rarity::Common;
  AdventureRun run({seat}, Map(1, {RoomType::Shop}), 97);
  Check(run.OfferPotion(a, PotionId::BloodPotion) &&
            run.ResolvePotion(a, true) && run.Enter(0) &&
            run.BuyPotion(a, 1, 0, 0) && run.BuyPotion(a, 1, 0, 1),
        "未能填满交易测试的药水栏");
  const auto original = run.Resources().Assets(a)->potions.held();
  const auto gold = run.Resources().Players()[0].gold;
  const auto price = run.Stock(a)->potions[2].price;
  Check(original.size() == 3 && gold >= price && !run.BuyPotion(a, 1, 0, 2) &&
            !run.BuyPotion(a, 1, 0, 2, 0) && !run.Stock(a)->potions[2].sold &&
            run.Resources().Assets(a)->potions.held() == original &&
            run.Resources().Players()[0].gold == gold,
        "满药水栏不得扣款、覆盖或标售罄");
  Check(run.UsePotionOutsideBattle(a, 0) &&
            run.Resources().Players()[0].hp == 600 &&
            run.BuyPotion(a, 1, 0, 2) && run.Stock(a)->potions[2].sold &&
            run.Resources().Players()[0].gold == gold - price,
        "腾位后未能成功购买");
}

/***************************************************************************
  函数名称：CheckChaosRefillCheckpoint
  功    能：验证混沌补充检查点的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Fixture、Map、Check。
 ***************************************************************************/
void CheckChaosRefillCheckpoint() {
  auto seat = Fixture(a);
  seat.ancient->potionRequest = Rarity::Rare;
  AdventureRun run({seat, Fixture(b)}, Map(1, {RoomType::Shop}), 20);
  Check(run.OfferPotion(a, PotionId::ChaosPotion) && run.ResolvePotion(a, true),
        "混沌药水初始发放失败");
  AdventureRun before(run.Checkpoint().value());
  Check(!run.UsePotionOutsideBattle(b, 0) && run.UsePotionOutsideBattle(a, 0) &&
            before.UsePotionOutsideBattle(a, 0),
        "混沌药水应在非战斗场景且独立于队友使用");
  const auto& bag = run.Resources().Assets(a)->potions;
  Check(bag.full() &&
            bag.held() == before.Resources().Assets(a)->potions.held() &&
            run.Resources().Assets(b)->potions.held().empty() &&
            run.Resources().Assets(a)->potionRolls == 1,
        "混沌补给未按个人随机流稳定入账");
  AdventureRun after(run.Checkpoint().value());
  Check(after.Resources().Assets(a)->potions.held() == bag.held() &&
            after.Resources().Assets(a)->potionRolls == 1,
        "混沌补给结果或随机位置未随存档保存");
}

/***************************************************************************
  函数名称：CheckCauldron
  功    能：验证大锅的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckCauldron() {
  for (unsigned seed = 0; seed < 60; ++seed) {
    auto seat = Fixture(a, 510);
    seat.ancient->potionRequest = Rarity::Common;
    seat.ancient->goldBonus = 500;
    AdventureRun run({seat}, Map(1, {RoomType::Shop}), seed);
    Check(run.OfferPotion(a, PotionId::BloodPotion) &&
              run.ResolvePotion(a, true) && run.Enter(0),
          "大锅测试商店打不开");
    const auto offer = run.OpenRelics(a);
    if (!offer || offer->slots.at(2).id != ShopRelic(1)) continue;
    Check(run.BuyPotion(a, 1, 0, 0) && run.BuyPotion(a, 1, 0, 1) &&
              run.ChooseRelic(a, 1, 0, 2) && !run.ChooseRelic(a, 1, 0, 2),
          "大锅满栏仍应可购且只发放一次");
    const auto rewards = run.Resources().Assets(a)->drops;
    Check(rewards.size() == 5 && run.Resources().Assets(a)->potions.full(),
          "大锅没有锁定五瓶待领药水");
    AdventureRun restored(run.Checkpoint().value());
    for (std::size_t i = 0; i < rewards.size(); ++i) {
      Check(restored.RevealPotion(a) == rewards[i] &&
                !restored.ResolvePotion(a, true),
            "满栏大锅奖励必须等待替换或放弃");
      Check(i == 0 ? restored.ResolvePotion(a, true, 0)
                   : restored.ResolvePotion(a, false),
            "大锅逐瓶替换或放弃失败");
    }
    Check(!restored.RevealPotion(a) &&
              restored.Resources().Assets(a)->potions.held()[0] == rewards[0],
          "大锅领奖不应补发或覆盖未选栏位");
    return;
  }
  throw std::runtime_error("缺少大锅货架样本");
}

/***************************************************************************
  函数名称：CheckBossGate
  功    能：验证首领条件的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Map、Fixture、Check。
 ***************************************************************************/
void CheckBossGate() {
  const auto map = Map(1, {RoomType::Boss});
  AdventureRun run({Fixture(a), Fixture(b)}, map, 292);
  Check(run.Enter(0) && run.StartBattle(first, 86).update.frame,
        "双人首领无法开战");
  Win(run);
  Check(!run.Checkpoint() && !run.OpenBossRelics(a),
        "战后待选牌不应回滚或提前领首领奖励");
  Skip(run, first, a);
  Check(!run.OpenBossRelics(a), "队友未选牌");
  Skip(run, first, b);
  const auto left = run.OpenBossRelics(a).value();
  const auto right = run.OpenBossRelics(b).value();
  const auto stage2 = Map(2, {RoomType::Monster}, StageBoss::Giant);
  Check(
      !run.AdvanceStage(stage2) &&
          !run.ChooseBossRelic(a, StageBoss::Medusa, left.relics[2]) &&
          !run.ChooseBossRelic(a, StageBoss::Taotie, RelicDefinitionId{999}) &&
          run.ChooseBossRelic(a, StageBoss::Taotie, left.relics[2]) &&
          !run.ChooseBossRelic(a, StageBoss::Taotie, left.relics[0]) &&
          !run.AdvanceStage(stage2),
      "首领奖励未按席位锁定或允许重复换图");
  AdventureRun saved(run.Checkpoint().value());
  Check(saved.OpenBossRelics(b)->relics == right.relics &&
            saved.ChooseBossRelic(b, StageBoss::Taotie, right.relics[0]) &&
            saved.AdvanceStage(stage2),
        "首领候选未持久化或双方领取后仍无法换图");
  Check(
      saved.Resources().Assets(a)->acquisitionOrder.back() == left.relics[2] &&
          saved.Resources().Assets(b)->acquisitionOrder.back() ==
              right.relics[0] &&
          saved.Enter(0) && saved.StartBattle(second, 86).update.frame,
      "个人遗物未跨图继承");
  const auto snap = saved.Snapshot();
  Check(snap.players[0].energy == 3 && snap.players[1].energy == 4,
        "有代价的能量遗物影响错误席位");
  Win(saved);
  Skip(saved, second, a);
  Skip(saved, second, b);
  Check(saved.Resources().Players()[0].maxHp == 603 &&
            saved.Resources().Players()[1].maxHp == 600,
        "黑曜胃石未按本人普通战跳过触发");
}

/***************************************************************************
  函数名称：CheckEventRetry
  功    能：验证事件重试的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckEventRetry() {
  const auto map = Map(1, {RoomType::Shop, RoomType::Event, RoomType::Monster,
                           RoomType::Monster});
  std::set<EventId> seen;
  for (const auto& e : EventCatalog())
    if (e.id != EventId::T05) seen.insert(e.id);
  for (unsigned seed = 1; seed < 50; ++seed) {
    AdventureRun run({warrior}, map, seed, seen, {15, 15, 35, 35, 100});
    Check(run.Enter(0) && run.Enter(1), "事件路径不可达");
    if (!run.Rooms().Current()) continue;
    Check(run.Vote(a, 2) && run.SettleEvent() && run.Enter(2) &&
              run.StartBattle(first, 55).update.frame &&
              run.Snapshot().players[0].combatant.block == 10 &&
              run.Resources().Assets(a)->pending.size() == 1,
          "边料效果未在清盾后触发");
    const auto checkpoint = run.Checkpoint().value();
    Check(run.Cancel(first) && !run.Cancel(first) &&
              run.Resources().Assets(a)->pending.size() == 1,
          "取消不应核销增益");
    AdventureRun retry(checkpoint);
    Check(!retry.StartBattle(first, 55).update.frame &&
              !retry.StartBattle(second, 99).update.frame &&
              retry.StartBattle(second, 55).update.frame &&
              retry.Snapshot().players[0].combatant.block == 10,
          "重试未重建同一增益或复用旧编号");
    Win(retry);
    Skip(retry, second, a);
    const auto drop = retry.RevealPotion(a);
    Check(drop && retry.RevealPotion(a) == drop &&
              retry.Resources().Assets(a)->pending.empty() &&
              retry.Resources().Players()[0].gold == 114 && !retry.Enter(3) &&
              retry.ResolvePotion(a, true) && !retry.ResolvePotion(a, true) &&
              !retry.RevealPotion(a) && retry.Enter(3) &&
              retry.StartBattle(third, 55).update.frame &&
              retry.Snapshot().players[0].combatant.block == 0,
          "重复掉落、重复核销或已用增益带入下一场");
    return;
  }
  throw std::runtime_error("测试种子未覆盖磨具摊");
}

/***************************************************************************
  函数名称：CheckMirrorAndPrices
  功    能：验证镜像与价格的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckMirrorAndPrices() {
  auto seat = Fixture(a);
  const auto strike = CardId(CardPool::Ironclad, 1);
  const auto waveBase = CardId(CardPool::Event, 11);
  const auto waveNext = CardId(CardPool::Event, 12);
  const auto waveMax = CardId(CardPool::Event, 13);
  seat.ancient->deck[1].upgraded =
      false;  // 同定义的相邻槽位，只有被选中的实例升级。
  seat.ancient->deck.push_back({waveBase});
  seat.ancient->deck.push_back({waveMax});
  AdventureRun run({seat}, Map(1, {RoomType::Boss}), 293);
  Check(run.Enter(0) && run.StartBattle(first, 42).update.frame,
        "印章测试开战失败");
  Win(run);
  Skip(run, first, a);
  const auto stomach = BossRelicId(StageBoss::Taotie, 2);
  Check(run.OpenBossRelics(a)->relics[2] == stomach &&
            run.ChooseBossRelic(a, StageBoss::Taotie, stomach),
        "未按阶段接入黑曜胃石");
  Check(run.AdvanceStage(Map(2, {RoomType::Boss}, StageBoss::Mirror)) &&
            run.Enter(0) && run.StartBattle(second, 43).update.frame,
        "镜中人缺少可用三栏");
  Win(run);
  FirstPick rng;
  const auto reward = run.OpenCards(second, a, rng);
  Check(reward && run.ChooseCard(second, a, 0), "未能领取镜中人稀有牌");
  const auto offer = run.OpenBossRelics(a).value();
  const auto stamp = BossRelicId(StageBoss::Mirror, 3);
  const auto index = run.Resources().Players()[0].deck.size() - 1;
  const auto before = run.Resources().Players()[0].deck;
  const auto slots = offer.ValidStampSlots(before);
  const auto checkpoint = run.Checkpoint().value();
  Check(offer.relics[2] == stamp &&
            std::binary_search(slots.begin(), slots.end(), index) &&
            !run.ChooseBossRelic(a, StageBoss::Taotie, stamp, {index}) &&
            !run.ChooseBossRelic(a, StageBoss::Mirror, stamp) &&
            !run.ChooseBossRelic(a, StageBoss::Mirror, stamp, {index, index}) &&
            !run.ChooseBossRelic(a, StageBoss::Mirror, stamp, {index + 1}) &&
            !run.OpenBossRelics(a)->selected &&
            !run.Resources().Assets(a)->relics.count(stamp) &&
            run.Resources().Players()[0].deck.size() == before.size() &&
            !run.Resources().Players()[0].deck[index].upgraded,
        "过期或非法目标不得改牌、发放遗物或锁死奖励");
  const auto checkCopy = [&](AdventureRun& branch, std::size_t slot,
                             DeckEntry expected) {
    Check(branch.ChooseBossRelic(a, StageBoss::Mirror, stamp, {slot}) &&
              !branch.ChooseBossRelic(a, StageBoss::Mirror, stamp, {slot}) &&
              branch.Resources().Assets(a)->relics.count(stamp) == 1,
          "印章应只生效一次");
    const auto& deck = branch.Resources().Players()[0].deck;
    Check(deck.size() == before.size() + 1 &&
              deck.back().definition == expected.definition &&
              deck.back().upgraded == expected.upgraded,
          "印章没有增加一张真实形态的永久副本");
    for (std::size_t i = 0; i < before.size(); ++i) {
      const auto card = i == slot ? expected : before[i];
      Check(deck[i].definition == card.definition &&
                deck[i].upgraded == card.upgraded,
            "只允许升级选中的下标，其他同名牌必须保持不变");
    }
  };
  checkCopy(run, index, {reward->choices[0].definition, true});
  const auto decoded = DecodeAdventure(EncodeAdventure(checkpoint));
  Check(decoded.has_value(), "印章待领取记录不能解码");
  for (const auto& [slot, expected] :
       std::vector<std::pair<std::size_t, DeckEntry>>{{0, {strike, true}},
                                                      {1, {strike, true}},
                                                      {10, {waveNext}},
                                                      {11, {waveMax}}}) {
    AdventureRun branch(*decoded);
    const auto reissued = branch.OpenBossRelics(a);
    Check(reissued && reissued->ValidStampSlots(
                          branch.Resources().Players()[0].deck) == slots,
          "恢复锁定的首领奖励时必须还原每个合法下标");
    checkCopy(branch, slot, expected);
  }

  // 对照同一货架的锁定原价和会员折扣，避免对特价牌连续四舍五入。
  const auto shop = Map(1, {RoomType::Shop});
  for (unsigned seed = 0; seed < 60; ++seed) {
    AdventureRun buyer({Fixture(a)}, shop, seed);
    Check(buyer.Enter(0).has_value(), "会员商店未开放");
    const auto relics = buyer.OpenRelics(a).value();
    if (relics.slots.at(2).id != ShopRelic(9)) continue;
    const auto prices = buyer.Resources().Assets(a)->shops.at({1, 0});
    Check(buyer.ChooseRelic(a, 1, 0, 2), "商会会员卡未能购买");
    const auto after = buyer.Stock(a).value();
    for (std::size_t i = 0; i < prices.cards.size(); ++i) {
      const auto& item = prices.cards[i];
      Check(after.cards[i].price ==
                    ShopPrice(item.price, true, item.halfPriceCard) &&
                after.cards[i].card.definition == item.card.definition,
            "会员购买后重抽或重复取整");
    }
    Check(after.potions[0].price == ShopPrice(prices.potions[0].price, true),
          "会员折扣未覆盖药水");
    return;
  }
  throw std::runtime_error("缺少会员货架样本");
}

/***************************************************************************
  函数名称：CheckFinalEvents
  功    能：验证最终事件的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 EventCatalog、GenerateStageMap、Check。
 ***************************************************************************/
void CheckFinalEvents() {
  for (const auto id :
       {EventId::F01, EventId::F02, EventId::F03, EventId::F04, EventId::F05}) {
    std::set<EventId> seen;
    for (const auto& event : EventCatalog())
      if (event.id != id) seen.insert(event.id);
    for (std::size_t option : {0u, 1u}) {
      constexpr unsigned seed = 7;
      AdventureRun run({warrior}, GenerateStageMap(4, seed).value(), seed,
                       seen);
      Check(run.Enter(2) && run.Rooms().Current() &&
                run.Rooms().Current()->id == id && run.Vote(a, option) &&
                run.SettleEvent() && run.Enter(3),
            "备战事件任一分支都应可正式选择和结算");
      const auto benefit = EventBenefitRelic(id, option, true).value();
      const auto* assets = run.Resources().Assets(a);
      Check(assets->pending.size() == 1 &&
                assets->pending.front().event == id &&
                assets->pending.front().option == option &&
                !assets->relics.count(benefit),
            "巨龙备战应只登记一次、不能写入永久遗物");
      const auto verify = [&](BattleId battle) {
        const auto start = run.StartBattle(battle, 42);
        const auto& setup = run.StartedSetup();
        Check(start.update.frame && setup &&
                  setup->encounter == EnemyLineup{DragonDefinition(1)->id} &&
                  std::count(setup->players[0].relics.begin(),
                             setup->players[0].relics.end(), benefit) == 1,
              "巨龙入场未恰好装配所选分支");
        const auto& slot = start.update.frame->snapshot.players.front();
        const auto stacks = [&](StatusTypeId kind) {
          const auto& statuses = slot.combatant.statuses;
          const auto it =
              std::find_if(statuses.begin(), statuses.end(),
                           [=](const auto& s) { return s.type == kind; });
          return it == statuses.end() ? 0 : it->stacks;
        };
        const bool coin = id == EventId::F02 && option == 0;
        const bool tool = id == EventId::F05;
        Check(slot.energy == (id == EventId::F01 && option == 0 ? 5 : 3) &&
                  slot.combatant.block == 0 &&
                  stacks(kArtifactStatus) ==
                      (id == EventId::F04 && option == 0 ? 1 : 0) &&
                  stacks(kStrengthStatus) ==
                      (id == EventId::F04 && option == 1 ? 2 : 0) &&
                  slot.hand.size() == (coin || tool ? 6u : 5u),
              "巨龙首轮实际资源或状态不符");
        if (coin || tool) {
          const auto card =
              coin ? CardId(CardPool::Special, 3)
                   : CardId(CardPool::Colorless, option == 0 ? 10 : 12);
          const bool upgraded = tool && option == 0;
          Check(std::count_if(slot.hand.begin(), slot.hand.end(),
                              [&](const auto& held) {
                                return held.definition == card &&
                                       held.upgraded == upgraded;
                              }) == 1 &&
                    setup->players[0].permanentDeck.size() == 10 &&
                    run.Resources().Players()[0].deck.size() == 10,
                "临时牌形态错误、重复生成或被写入永久牌组");
        }
      };
      verify(first);
      Check(run.Cancel(first) && run.Resources().Assets(a)->pending.size() == 1,
            "巨龙重试丢失已登记的个人奖励");
      verify(second);

      // 用同一备战事件连到非巨龙实战，验证入场过滤而不只是合法地图没有其他出口。
      AdventureRun other({Fixture(a)},
                         Map(4, {RoomType::Event, RoomType::Boss}), seed, seen);
      Check(other.Enter(0) && other.Vote(a, option) && other.SettleEvent() &&
                other.Enter(1),
            "非巨龙战隔离夹具未保留待兑现收益");
      const auto start = other.StartBattle(first, 42);
      const auto& setup = other.StartedSetup();
      Check(start.update.frame && setup &&
                setup->encounter == BossLineup(StageBoss::Taotie, 1) &&
                setup->players[0].relics.empty(),
            "巨龙备战分支错误装入非巨龙战");
      const auto& slot = start.update.frame->snapshot.players.front();
      Check(slot.energy == 3 && slot.hand.size() == 5 &&
                slot.combatant.block == 0 && slot.combatant.statuses.empty(),
            "非巨龙战首轮受到了巨龙备战收益");
      Win(other);
      Check(other.Resources().Assets(a)->pending.size() == 1,
            "非巨龙胜利不得核销备战收益");
    }
  }
}

/***************************************************************************
  函数名称：CheckDragonDefeat
  功    能：验证巨龙战败的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateStageMap、Check、run.Enter。
 ***************************************************************************/
void CheckDragonDefeat() {
  AdventureRun run({warrior}, GenerateStageMap(4, 7).value(), 7);
  Check(run.Enter(1) && run.Camp(a, CampAction::Rest) && run.Enter(3) &&
            run.StartBattle(first, 7).update.frame && !run.Won(),
        "最终地图未进入巨龙战");
  for (unsigned i = 1; i <= 32 && !run.Snapshot().outcome; ++i) {
    const auto u = run.Submit(
        a, {run.Snapshot().stamp, a, CommandId{i}, i, EndTurnCommand{}});
    Check(u.frame && !u.stopped, "巨龙行动中断");
  }
  const auto loss = run.Finish();
  Check(loss && loss->outcome == BattleOutcome::Defeat && !run.Won() &&
            !run.Finish() && !run.StartBattle(second, 7).update.frame &&
            run.Resources().Players()[0].gold == 99,
        "巨龙战败不能通关或领奖");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行Campaign相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckTransactions();
    CheckFullPotionPurchase();
    CheckChaosRefillCheckpoint();
    CheckCauldron();
    CheckBossGate();
    CheckEventRetry();
    CheckMirrorAndPrices();
    CheckFinalEvents();
    CheckDragonDefeat();
    std::cout
        << "[PASS] 商店、首领双人门禁、局外药水、真实战斗重试与巨龙失败\n";
    return 0;
  } catch (const std::exception& ex) {
    std::cerr << "[FAIL] " << ex.what() << '\n';
    return 1;
  }
}
