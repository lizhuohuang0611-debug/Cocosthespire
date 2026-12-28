/***************************************************************************
  文件名称：BattleSystem.cpp
  功    能：实现受理战斗命令，按席位校验序号并发布快照与事件。
  调用关系：根据 ContentRegistry 装配 Session，
            调用 TurnManager 和 ActionExecutor 推进状态。
  说    明：按席位缓存原命令和回执，重传时核对内容，避免重复结算。
 ***************************************************************************/
#include "Core/Contracts/BattleSystem.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <random>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/StatusActions.h"
#include "Battle/Systems/BattleLifecycle.h"
#include "Battle/Systems/BossMechanics.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Core/Contracts/StatusIds.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/CardMutationSystem.h"
#include "Battle/Systems/CardCostSystem.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Model/BattleState.h"

namespace cts::battle
{
  namespace
  {
    /***************************************************************************
      函数名称：PrioritizeOpeningCards
      功    能：把每个席位的固有实例稳定移到初始抽牌堆顶。
      输入参数：state：已初始洗牌的战斗；config：已校验的内容定义。
      返 回 值：无。
      说    明：back()为堆顶；组内保留原洗牌顺序，不消耗额外RNG，不创建抽牌事件或改变补牌次数。
                只由正式开场入口调用一次。
     ***************************************************************************/
    void PrioritizeOpeningCards(BattleState &state, const TurnConfig &config)
    {
      std::vector<CardInstanceId> innate_ids;
      for (const auto &instance : state.cardInstances)
      {
        const auto definition = std::find_if(
            config.cards.begin(), config.cards.end(),
            [&](const auto &card)
            { return card.id == instance.definition; });
        // ContentAssembly 已验证定义存在且升级形态可用。
        if (definition == config.cards.end() ||
            (instance.upgraded && !definition->upgraded))
        {
          throw std::logic_error("Invalid opening card definition");
        }
        const auto &form =
            instance.upgraded ? *definition->upgraded : definition->base;
        if (form.innate)
          innate_ids.push_back(instance.id);
      }
      if (innate_ids.empty())
        return;
      std::sort(innate_ids.begin(), innate_ids.end());
      for (auto &player : state.players)
      {
        auto &draw = player.piles.draw;
        std::stable_partition(draw.begin(), draw.end(), [&](CardInstanceId id)
                              { return !std::binary_search(innate_ids.begin(), innate_ids.end(), id); });
      }
    }

    /***************************************************************************
      函数名称：SameCommand
      功    能：逐字段比较命令载荷，不以哈希碰撞代替相等。
      输入参数：a：第一个比较对象；b：两条命令。
      返 回 值：完全相同则true。
      说    明：选择列表顺序属于载荷；空命令按variant类型比较。
     ***************************************************************************/
    bool SameCommand(const BattleCommand &a, const BattleCommand &b)
    {
      if (a.index() != b.index())
        return false;
      if (const auto *x = std::get_if<PlayCardCommand>(&a))
      {
        const auto &y = std::get<PlayCardCommand>(b);
        return x->card == y.card && x->targets == y.targets;
      }
      if (const auto *x = std::get_if<ChooseTargetCommand>(&a))
      {
        const auto &y = std::get<ChooseTargetCommand>(b);
        return x->request == y.request && x->targets == y.targets;
      }
      if (const auto *x = std::get_if<ChooseCardsCommand>(&a))
      {
        const auto &y = std::get<ChooseCardsCommand>(b);
        return x->request == y.request && x->cards == y.cards;
      }
      if (const auto *x = std::get_if<UsePotionCommand>(&a))
      {
        const auto &y = std::get<UsePotionCommand>(b);
        return x->potion == y.potion && x->targets == y.targets &&
               x->slot == y.slot;
      }
      return true;
    }

    /***************************************************************************
      函数名称：SameEnvelope
      功    能：比较命令重传的完整原始信封。
      输入参数：a：第一个比较对象；b：第二个比较对象。
      返 回 值：完全相同则true。
      说    明：同一个ID改动观察版本、序号或载荷均属于冲突。
     ***************************************************************************/
    bool SameEnvelope(const CommandEnvelope &a, const CommandEnvelope &b)
    {
      return a.observed.battle == b.observed.battle &&
             a.observed.round == b.observed.round &&
             a.observed.version == b.observed.version &&
             a.claimedPlayer == b.claimedPlayer && a.id == b.id &&
             a.clientSequence == b.clientSequence &&
             SameCommand(a.command, b.command);
    }

    /***************************************************************************
      函数名称：Combatant
      功    能：复制玩家或敌人的可公开属性及状态。
      输入参数：entity：原始实体。
      返 回 值：独立CombatantView。
      说    明：死亡实体保留身份；状态来源、随机流不公开。
     ***************************************************************************/
    template <typename Entity>
    CombatantView Combatant(const Entity &entity)
    {
      CombatantView view{entity.entity, entity.hp, entity.maxHp, entity.block, {}};
      for (const auto &status : entity.statuses)
      {
        view.statuses.push_back(
            {status.type, status.stacks, status.remainingTurns});
      }
      return view;
    }

    /***************************************************************************
      类型名称：Ability
      功    能：为能力定义类型别名。
      说    明：对应 PlayerAbility，用于战斗规则中的能力。
     ***************************************************************************/
    using Ability = PlayerAbility;
    /***************************************************************************
      类型名称：Timing
      功    能：为触发时机定义类型别名。
      说    明：对应 CardTiming，用于战斗规则中的触发时机。
     ***************************************************************************/
    using Timing = CardTiming;
    /***************************************************************************
      类型名称：Response
      功    能：为响应定义类型别名。
      说    明：对应 CardResponse，用于战斗规则中的响应。
     ***************************************************************************/
    using Response = CardResponse;

    // 依据已登记的触发规格而不是卡名、手牌或已打出事件。不同触发各自展示：
    // 即使数值相同，两次独立伤害/抽牌也不等于一次合并的效果。
    /***************************************************************************
      函数名称：TriggerAbility
      功    能：取得触发器能力。
      输入参数：spec：待解释的效果规格。
      返 回 值：能力，未取得结果时为空。
      说    明：遇到不满足条件的输入时提前返回 std::nullopt。
     ***************************************************************************/
    std::optional<Ability> TriggerAbility(const CardTriggerSpec &spec)
    {
      const auto when = spec.timing;
      switch (spec.response)
      {
      case Response::KeepBlock:
        return Ability::KeepBlock;
      case Response::KeepHand:
        return spec.once ? Ability::KeepHandThisTurn : Ability::KeepHand;
      case Response::Block:
        switch (when)
        {
        case Timing::TurnStart:
          return Ability::OpeningBlock;
        case Timing::Played:
          return spec.filter == CardClass::Attack ? Ability::AttackBlock
                                                  : Ability::PlayedBlock;
        case Timing::Exhausted:
          return Ability::ExhaustBlock;
        case Timing::GainedFocus:
          return Ability::FocusBlock;
        case Timing::AllyAttackSegment:
          return Ability::AllyAttackBlock;
        default:
          return std::nullopt;
        }
      case Response::Energy:
        switch (when)
        {
        case Timing::TurnStart:
          return Ability::OpeningEnergy;
        case Timing::Drew:
          return Ability::EveryTenthDrawEnergy;
        case Timing::PaidFixedCard:
          return Ability::PaidCardOnceEnergy;
        default:
          return std::nullopt;
        }
      case Response::Draw:
        switch (when)
        {
        case Timing::TurnStart:
          return Ability::OpeningDraw;
        case Timing::AfterDraw:
          return Ability::AfterDrawExtra;
        case Timing::Exhausted:
          return Ability::ExhaustDraw;
        case Timing::AppliedVulnerable:
          return Ability::VulnerableDraw;
        case Timing::Shuffled:
          return Ability::ShuffleOnceDraw;
        default:
          return std::nullopt;
        }
      case Response::Strength:
        return when == Timing::LostHp ? Ability::HpLossStrength
                                      : Ability::OpeningStrength;
      case Response::Focus:
        return when == Timing::Drew ? Ability::DrawFocus : Ability::AttackFocus;
      case Response::DamageAll:
        switch (when)
        {
        case Timing::TurnStart:
          return Ability::GrowingDamage;
        case Timing::TurnEnd:
          return Ability::EndBomb;
        case Timing::Played:
          return Ability::EveryFifthDamage;
        case Timing::LostHp:
          return Ability::HpLossDamage;
        case Timing::PlayerDrew:
          return Ability::DrawDamage;
        default:
          return std::nullopt;
        }
      case Response::DamageRandom:
        return when == Timing::GainedBlock ? Ability::GainBlockDamage
                                           : Ability::PlayedDamage;
      case Response::PoisonAll:
        return when == Timing::Drew ? Ability::DrawPoison
                                    : Ability::OpeningPoison;
      case Response::Generate:
        return spec.once ? Ability::Nightmare : Ability::OpeningShiv;
      case Response::Retaliate:
        return Ability::Thorns;
      case Response::RendSource:
        return Ability::RendAttacker;
      case Response::PoisonSource:
        return Ability::HitPoison;
      case Response::PlayRandomAttack:
        return Ability::EndRandomAttack;
      case Response::ReturnAttack:
        return Ability::ReturnAttack;
      case Response::RandomDiscardReturn:
        return Ability::DiscardReturn;
      case Response::ReturnCard:
        return Ability::ReturnCard;
      case Response::DrawIfFocused:
        return Ability::FocusDraw;
      case Response::ClearFocus:
        return Ability::EndClearFocus;
      case Response::AdjustDraw:
        return Ability::DrawPenalty;
      case Response::LoseHp:
        return Ability::OpeningHpLoss;
      case Response::Vulnerable:
        return Ability::OpeningVulnerable;
      case Response::Dexterity:
        return Ability::OpeningDexterity;
      case Response::AutoPlay:
        return Ability::AfterDrawAutoPlay;
      case Response::AttackBoost:
        return Ability::AttackBoostNext;
      case Response::BlockStored:
        return Ability::StoredBlock;
      case Response::DrawOnShuffle:
        return Ability::ShuffleFetch;
      case Response::BlockOnDefend:
        return Ability::DefendBlock;
      case Response::DamageSource:
        return Ability::DebuffDamage;
      case Response::DiscardOne:
        return Ability::AfterDrawDiscard;
      case Response::CopyThirdAttack:
        return Ability::ThirdAttackCopy;
      case Response::BoundHpLoss:
        return Ability::BoundHpLoss;
      case Response::WeakenOnAttack:
        return Ability::WeakenOnAttack;
      case Response::PoisonAllyTarget:
        return Ability::PoisonAllyTarget;
      case Response::Magnetism:
        return Ability::Magnetism;
      case Response::Calamity:
        return Ability::Calamity;
      case Response::Entropy:
        return Ability::Entropy;
      default:
        return std::nullopt; // 即时响应已结算，或由下方独立运行态投影。
      }
    }

    /***************************************************************************
      函数名称：AppendPlayerAbilities
      功    能：向参战者视图补充玩家当前可见的能力。
      输入参数：state：战斗状态；player：玩家状态；view：待补充的公开视图。
      返 回 值：无。
      说    明：跳过已死亡玩家和已关闭的战斗。
     ***************************************************************************/
    void AppendPlayerAbilities(const BattleState &state, const PlayerState &player,
                               CombatantView &view)
    {
      if (!player.isAlive() || BattleLifecycle::IsClosed(state))
        return;
      const auto round = state.stamp.round;
      const auto add = [&](Ability ability, int amount = 1,
                           std::optional<std::uint32_t> remaining = std::nullopt,
                           std::uint32_t untilTrigger = 0)
      {
        if (amount != 0)
          view.statuses.push_back(
              {PlayerAbilityId(ability, untilTrigger), amount, remaining});
      };
      const auto thisRound = [&](Ability ability, std::uint32_t marker)
      {
        if (marker && marker == round)
          add(ability, 1, 1);
      };
      const auto liveEnemy = [&](EntityId id)
      {
        const auto *enemy = state.findEnemy(id);
        return enemy && enemy->isAlive();
      };

      if (player.attackDexterity != 0)
        view.statuses.push_back(
            {kAttackDexterityViewStatus, player.attackDexterity, std::nullopt});
      if (player.keepBlockRound > round)
      {
        const auto nextStarts = player.keepBlockRound - round;
        add(Ability::KeepBlockNext,
            static_cast<int>(std::min<std::uint32_t>(
                nextStarts, std::numeric_limits<int>::max())),
            nextStarts + 1);
      }
      thisRound(Ability::NoDraw, player.noDrawRound);
      thisRound(Ability::FocusGuard, player.protectFocusRound);
      thisRound(Ability::DoubleBlock, player.doubleBlockRound);
      thisRound(Ability::AttackBoost, player.attackBoostRound);
      thisRound(Ability::Colossus, player.colossusRound);
      if (player.noCardBlockUntil && player.noCardBlockUntil >= round)
        add(Ability::NoCardBlock, 1, player.noCardBlockUntil - round + 1);
      add(Ability::FreeAttack, player.freeAttacks);
      add(Ability::FreeSkill, player.freeSkills);
      add(Ability::ReplayAttack, player.replayAttacks, 1);
      add(Ability::ReplaySkill, player.replaySkills, 1);
      if (player.replayFirstAttack)
        add(Ability::ReplayFirstAttack, 1, 1);
      if (player.slySkills)
        add(Ability::SlySkills);
      if (player.returnFirstCard)
        add(player.returnedCardRound == round ? Ability::NostalgiaSpent
                                              : Ability::Nostalgia);
      if (player.autoPlayStrikes)
        add(Ability::AutoStrikes);
      if (player.corruption)
        add(Ability::Corruption);
      add(Ability::Cruelty, player.crueltyPercent);
      if (player.firstCardBlock)
        add(player.firstBlockRound == round ? Ability::FirstBlockSpent
                                            : Ability::FirstBlock);
      if (player.bodyguard)
        add(Ability::Bodyguard);
      add(Ability::ShivBonus, player.shivBonus);
      add(player.shivPlayedRound == round ? Ability::FirstShivSpent
                                          : Ability::FirstShiv,
          player.firstShivBonus);
      add(Ability::PoisonTicks, player.extraPoisonTicks);
      add(Ability::Tracking, player.weakTargetAttackBonus);
      add(Ability::Flank,
          static_cast<int>(std::count_if(player.flankedEnemies.begin(),
                                         player.flankedEnemies.end(), liveEnemy)),
          1);

      const auto feintsPlus = static_cast<std::size_t>(
          std::count_if(player.ronin.feints.begin(), player.ronin.feints.end(),
                        [](const auto &entry)
                        { return entry.upgraded; }));
      add(Ability::RoninFeint,
          static_cast<int>(player.ronin.feints.size() - feintsPlus));
      add(Ability::RoninFeintPlus, static_cast<int>(feintsPlus));
      add(Ability::RoninFlow, static_cast<int>(player.ronin.flowLoss));
      if (player.ronin.delayEnemyAttacks)
        add(Ability::RoninDelay);
      std::map<std::uint32_t, int> deferred;
      for (const auto &hit : player.ronin.deferredHits)
        ++deferred[hit.hitRound < round ? 1u : 2u]; // 到期后仍要等实际结算动作。
      for (const auto &[remaining, count] : deferred)
        add(Ability::DeferredHits, count, remaining);

      for (const auto &active : player.triggers)
      {
        const auto &spec = active.spec;
        if (spec.timing == Timing::Killed ||
            (spec.thisTurn && active.startRound < round))
          continue;
        if ((spec.response == Response::BoundHpLoss ||
             spec.response == Response::WeakenOnAttack) &&
            !liveEnemy(active.boundTarget))
          continue;
        if (spec.response == Response::PoisonAllyTarget &&
            std::none_of(
                state.players.begin(), state.players.end(), [&](const auto &ally)
                { return ally.entity == active.boundTarget && ally.isAlive(); }))
          continue;
        if (spec.response == Response::ReturnCard &&
            std::none_of(state.cardInstances.begin(), state.cardInstances.end(),
                         [&](const auto &card)
                         {
                           return card.id == active.source &&
                                  card.owner == player.player;
                         }))
          continue;
        const auto ability = TriggerAbility(spec);
        if (!ability)
          continue;
        std::optional<std::uint32_t> remaining;
        if (spec.thisTurn ||
            (spec.once && (spec.timing == Timing::TurnStart ||
                           spec.timing == Timing::TurnEnd)) ||
            active.startRound > round)
          remaining = active.startRound > round ? active.startRound - round + 1 : 1;
        auto amount = spec.response == Response::ClearFocus ? 1 : spec.amount;
        if (spec.growth && spec.interval)
        {
          // 与触发结算相同，显示下一次实际响应的数值，不在生成快照时推进计数。
          const auto steps = active.occurrences / spec.interval;
          const auto limit =
              (std::numeric_limits<int>::max() - amount) / spec.growth;
          amount = steps > static_cast<std::uint64_t>(limit)
                       ? std::numeric_limits<int>::max()
                       : amount + static_cast<int>(steps) * spec.growth;
        }
        const auto interval = *ability == Ability::EveryFifthDamage ||
                                      *ability == Ability::EveryTenthDrawEnergy
                                  ? spec.interval
                                  : 0u;
        const auto progress =
            interval &&
                    interval <= (*ability == Ability::EveryFifthDamage ? 5u : 10u)
                ? interval -
                      static_cast<std::uint32_t>(active.occurrences % interval)
                : 0u;
        add(*ability, amount, remaining, progress);
      }
    }

    /***************************************************************************
      类型名称：CardIndex
      功    能：按实例编号索引本场卡牌。
      说    明：映射值借用实例表中的元素，构造视图时使用。
     ***************************************************************************/
    using CardIndex = std::unordered_map<std::uint64_t, const CardInstance *>;
    /***************************************************************************
      函数名称：IndexCards
      功    能：以卡牌实例编号建立本场卡牌索引。
      输入参数：state：战斗状态。
      返 回 值：实例编号到卡牌地址的映射。
      说    明：索引借用实例表中的元素，仅在构造视图期间使用。
     ***************************************************************************/
    CardIndex IndexCards(const BattleState &state)
    {
      CardIndex index;
      index.reserve(state.cardInstances.size());
      for (const auto &instance : state.cardInstances)
        index.emplace(static_cast<std::uint64_t>(instance.id), &instance);
      return index;
    }

    /***************************************************************************
      函数名称：HandCard
      功    能：根据实例和定义生成一张手牌的公开视图。
      输入参数：state：战斗状态；cards：参与处理的卡牌集合；index：目标索引；id：卡牌实例编号。
      返 回 值：包含当前卡面和实例信息的 CardView。
      说    明：通过实例索引定位卡牌，引用不一致时抛出 logic_error。
     ***************************************************************************/
    CardView HandCard(const BattleState &state,
                      const std::vector<CardDefinition> &cards,
                      const CardIndex &index, CardInstanceId id)
    {
      const auto found = index.find(static_cast<std::uint64_t>(id));
      if (found == index.end())
        throw std::logic_error("Snapshot missing card instance");
      const auto *instance = found->second;
      const auto *definition = FindBattleCard(state, cards, instance->definition);
      if (!definition || (instance->upgraded && !definition->upgraded))
      {
        throw std::logic_error("Snapshot missing card definition");
      }
      const auto &form =
          instance->upgraded ? *definition->upgraded : definition->base;
      const auto *owner = state.findPlayer(instance->owner);
      if (!owner)
        throw std::logic_error("Snapshot missing card owner");
      return CardCostSystem::Project(
          *instance, form, CardCostSystem::Quote(*owner, *instance, form, &state));
    }

    /***************************************************************************
      函数名称：MakeSnapshot
      功    能：在可发布边界构造完整公开快照。
      输入参数：state：战斗状态；cards：参与处理的卡牌集合；pending：实际选择请求。
      返 回 值：值快照。
      说    明：按文档双方手牌公开；仅公开其他牌区数量，不提供牌堆顺序。
     ***************************************************************************/
    BattleSnapshot MakeSnapshot(const BattleState &state,
                                const std::vector<CardDefinition> &cards,
                                const std::optional<PendingChoice> &pending)
    {
      BattleSnapshot result{};
      result.stamp = state.stamp;
      result.phase = state.phase;
      result.outcome = state.outcome;
      result.lastEvent = state.events.lastPublished();
      const auto index = IndexCards(state);
      const auto appendStatusPreviews = [&](CombatantView &unit)
      {
        if (std::any_of(unit.statuses.begin(), unit.statuses.end(),
                        [](const auto &status)
                        {
                          return IsSleepStatus(status.type) && status.stacks > 0;
                        }))
        {
          for (const auto type : {kStrengthStatus, kTemporaryStrengthStatus,
                                  kDexterityStatus, kTemporaryDexterityStatus})
          {
            const auto recorded =
                StatusSystem::Stacks(state, unit.id, type).value_or(0);
            const auto active =
                StatusSystem::EffectiveStacks(state, unit.id, type).value_or(0);
            if (active > std::max(0, recorded))
              unit.statuses.push_back(
                  {SleepStatPreviewStatus(type), active, std::nullopt});
          }
        }
        if (const int damage = PreviewPoisonDamage(state, unit.id); damage > 0)
          unit.statuses.push_back(
              {kPoisonDamagePreviewViewStatus, damage, std::nullopt});
      };
      for (const auto &player : state.players)
      {
        PlayerView view{};
        view.player = player.player;
        view.combatant = Combatant(player);
        appendStatusPreviews(view.combatant);
        AppendPlayerAbilities(state, player, view.combatant);
        view.energy = player.energy;
        view.ready = player.ready;
        view.potions = player.potions;
        view.potionCapacity = player.potionCapacity;
        for (const auto id : player.piles.hand)
        {
          view.hand.push_back(HandCard(state, cards, index, id));
        }
        view.piles = {static_cast<std::uint32_t>(player.piles.draw.size()),
                      static_cast<std::uint32_t>(player.piles.discard.size()),
                      static_cast<std::uint32_t>(player.piles.exhaust.size())};
        result.players.push_back(std::move(view));
      }
      for (const auto &enemy : state.enemies)
      {
        auto combatant = Combatant(enemy);
        appendStatusPreviews(combatant);
        if (enemy.isAlive() && enemy.dragonTransitionGuard)
          combatant.statuses.push_back(
              {kDragonTransitionGuardViewStatus, 1, std::nullopt});
        if (EnemyDefeat::IsFeigning(enemy))
          combatant.statuses.push_back({kFeigningViewStatus, 1, std::nullopt});
        if (enemy.monsterEscaped)
          combatant.statuses.push_back({kEscapedViewStatus, 1, std::nullopt});
        if (enemy.isAlive() && (enemy.monster == MonsterMechanic::Mirror ||
                                enemy.monster == MonsterMechanic::InfectionMinion))
          combatant.statuses.push_back({kMinionViewStatus, 1, std::nullopt});
        if (const auto remaining = EnemyDefeat::UndyingRemaining(enemy);
            remaining > 0)
          combatant.statuses.push_back(
              {kUndyingViewStatus, remaining, std::nullopt});
        if (enemy.isAlive())
        {
          if (enemy.monster != MonsterMechanic::None &&
              enemy.monster != MonsterMechanic::InfectionMinion &&
              enemy.monster != MonsterMechanic::BatSwarm)
          {
            combatant.statuses.push_back(
                {StatusTypeId{kMonsterAbilityStatusBase +
                              static_cast<std::uint32_t>(enemy.monster)},
                 1, std::nullopt});
          }
          if (enemy.mechanic == BossMechanic::Dragon && enemy.phase == 1)
          {
            const auto multiplier = state.enemyScalingMultiplier;
            combatant.statuses.push_back(
                {kDragonGreedViewStatus,
                 multiplier == kEnemyScalingDenominator ? 1 : multiplier,
                 std::nullopt});
          }
          else if (enemy.mechanic != BossMechanic::None)
          {
            combatant.statuses.push_back(
                {StatusTypeId{kBossAbilityStatusBase +
                              static_cast<std::uint32_t>(enemy.mechanic)},
                 1, std::nullopt});
          }
        }
        result.enemies.push_back({std::move(combatant),
                                  enemy.isAlive() ? enemy.intent : std::nullopt,
                                  enemy.phase});
      }
      if (pending)
      {
        result.pendingChoice = ChoiceView{pending->request, pending->owner,
                                          pending->rule, pending->options};
        if (pending->rule.domain == TargetDomain::GeneratedCards)
        {
          result.pendingChoice->cardOptions = pending->generatedOptions;
        }
        else
        {
          for (const auto &option : pending->options)
          {
            if (const auto *id = std::get_if<CardInstanceId>(&option))
            {
              result.pendingChoice->cardOptions.push_back(
                  HandCard(state, cards, index, *id));
            }
          }
        }
      }
      return result;
    }

    /***************************************************************************
      类型名称：FinishVictoryAction
      功    能：执行已锁定的胜利结算，复活死亡席位并写入最终结果。
      说    明：执行器通过 advance 推进该行为，成员保存baseline。
     ***************************************************************************/
    class FinishVictoryAction final : public GameAction
    {
    public:
      /***************************************************************************
        函数名称：FinishVictoryAction
        功    能：保存入场基准。
        输入参数：baseline：可信开战玩家记录。
        返 回 值：无。
        说    明：不保留外部容器引用。
       ***************************************************************************/
      explicit FinishVictoryAction(std::vector<PlayerSetup> baseline)
          : baseline_(std::move(baseline)) {}

      /***************************************************************************
        函数名称：advance
        功    能：验证胜利前提并恢复死亡队友的HP和入场最大HP。
        输入参数：context：权威状态；未命名的恢复输入：本步不读取选择结果。
        返 回 值：完成或内部故障。
        说    明：仅在VictorySettlement执行；不触发普通回合或重建牌堆。
       ***************************************************************************/
      StepResult advance(ActionContext &context, const ResumeInput &) override
      {
        auto &state = context.state();
        if (state.phase != BattlePhase::VictorySettlement ||
            state.players.size() != baseline_.size() ||
            std::none_of(state.players.begin(), state.players.end(),
                         [](const auto &p)
                         { return p.isAlive(); }) ||
            std::any_of(state.enemies.begin(), state.enemies.end(),
                        [](const auto &e)
                        { return e.isAlive(); }))
        {
          return ActionFault{ActionFaultCode::StateInvariant};
        }
        for (std::size_t i = 0; i < state.players.size(); ++i)
        {
          if (state.players[i].player != baseline_[i].player ||
              baseline_[i].maxHp <= 0)
          {
            return ActionFault{ActionFaultCode::StateInvariant};
          }
        }
        for (std::size_t i = 0; i < state.players.size(); ++i)
        {
          auto &player = state.players[i];
          if (!player.isAlive())
          {
            player.maxHp = std::max(player.maxHp, baseline_[i].maxHp);
            player.hp = 1;
            player.block = 0;
            player.energy = 0;
            player.statuses.clear();
            state.events.Record(
                PlayerRevivedEvent{player.player, player.hp, player.maxHp});
          }
        }
        state.phase = BattlePhase::Victory;
        state.outcome = BattleOutcome::Victory;
        state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
        state.events.Record(BattleEndedEvent{BattleOutcome::Victory});
        return StepCompleted{};
      }

    private:
      std::vector<PlayerSetup> baseline_;
    };

    /***************************************************************************
      类型名称：DispatchResult
      功    能：把内部出牌或回合结果映射为公共命令状态。
      说    明：游戏规则拒绝和技术故障分开，不让错误内容冒充游戏失败。
     ***************************************************************************/
    struct DispatchResult
    {
      CommandState state = CommandState::Resolved;
      CommandError error = CommandError::None;
      bool fault = false;
    };

    /***************************************************************************
      函数名称：Reject
      功    能：构造一条拒绝命令的内部结果。
      输入参数：error：拒绝原因（Fault无参数）。
      返 回 值：带指定错误码的 Rejected 结果。
      说    明：拒绝分支不请求发布新帧。
     ***************************************************************************/
    DispatchResult Reject(CommandError error)
    {
      return {CommandState::Rejected, error, false};
    }
    /***************************************************************************
      函数名称：Fault
      功    能：构造内部故障导致的中断结果。
      输入参数：无。
      返 回 值：状态为 Interrupted 的分派结果。
      说    明：调用方据此停止正常结算。
     ***************************************************************************/
    DispatchResult Fault()
    {
      return {CommandState::Interrupted, CommandError::None, true};
    }

    /***************************************************************************
      函数名称：MapPlay
      功    能：将真实PlayCardResult映射为公共结果。
      输入参数：result：内部出牌结果。
      返 回 值：统一结果。
      说    明：错误归属、未知卡统一为CardNotInHand，不泄露内部定义。
     ***************************************************************************/
    DispatchResult MapPlay(PlayCardResult result)
    {
      switch (result)
      {
      case PlayCardResult::Resolved:
      case PlayCardResult::ActorDied:
      case PlayCardResult::VictoryLocked:
      case PlayCardResult::Defeat:
        return {};
      case PlayCardResult::WaitingForChoice:
        return {CommandState::WaitingForInput, CommandError::None, false};
      case PlayCardResult::Busy:
        return Reject(CommandError::WaitingForChoice);
      case PlayCardResult::BattleClosed:
        return Reject(CommandError::BattleClosed);
      case PlayCardResult::WrongPhase:
        return Reject(CommandError::WrongPhase);
      case PlayCardResult::UnknownPlayer:
        return Reject(CommandError::WrongPlayer);
      case PlayCardResult::PlayerDead:
        return Reject(CommandError::PlayerDead);
      case PlayCardResult::AlreadyReady:
        return Reject(CommandError::AlreadyReady);
      case PlayCardResult::UnknownCard:
      case PlayCardResult::WrongOwner:
      case PlayCardResult::CardNotInHand:
        return Reject(CommandError::CardNotInHand);
      case PlayCardResult::InsufficientEnergy:
        return Reject(CommandError::InsufficientEnergy);
      case PlayCardResult::InvalidTarget:
        return Reject(CommandError::InvalidTarget);
      // 协议 v5 暂复用既有拒绝值；出牌命令中的 InvalidChoice 表示前置条件不满足。
      case PlayCardResult::ConditionNotMet:
        return Reject(CommandError::InvalidChoice);
      case PlayCardResult::InvalidContent:
      case PlayCardResult::InternalFault:
        return Fault();
      }
      return Fault();
    }

    /***************************************************************************
      函数名称：MapTurn
      功    能：将回合入口结果映射为统一命令回执。
      输入参数：result：内部回合结果。
      返 回 值：命令分派结果。
      说    明：Ready和撤销成功均属于已结算命令。
     ***************************************************************************/
    DispatchResult MapTurn(TurnResult result)
    {
      switch (result)
      {
      case TurnResult::Applied:
      case TurnResult::Advanced:
      case TurnResult::NoTransition:
      case TurnResult::VictoryLocked:
      case TurnResult::Defeat:
        return {};
      case TurnResult::WaitingForInput:
        return {CommandState::WaitingForInput, CommandError::None, false};
      case TurnResult::Busy:
        return Reject(CommandError::WaitingForChoice);
      case TurnResult::BattleClosed:
        return Reject(CommandError::BattleClosed);
      case TurnResult::WrongPhase:
        return Reject(CommandError::WrongPhase);
      case TurnResult::UnknownPlayer:
        return Reject(CommandError::WrongPlayer);
      case TurnResult::PlayerDead:
        return Reject(CommandError::PlayerDead);
      case TurnResult::AlreadyReady:
        return Reject(CommandError::AlreadyReady);
      case TurnResult::NotReady:
        return Reject(CommandError::NotReady);
      case TurnResult::InternalFault:
        return Fault();
      }
      return Fault();
    }
  } // namespace

  /***************************************************************************
    类型名称：BattleSystem::Session
    功    能：独占本场状态、执行器、回合管理、内容副本和回执缓存。
    说    明：Session固定地址；析构顺序先turns、后executor、最后state。回执按席位分开缓存，
              等待原命令只保存键，不缓存悬空指针。
   ***************************************************************************/
  struct BattleSystem::Session
  {
    /***************************************************************************
      类型名称：Receipt
      功    能：保留完整原始信封及最近一次回执。
      说    明：原命令恢复后只更新latest，不改变用于去重的original。
     ***************************************************************************/
    struct Receipt
    {
      CommandEnvelope original;
      CommandResult latest;
    };
    /***************************************************************************
      类型名称：Seat
      功    能：保存一个认证席位的连续序号和独立去重表。
      说    明：其他席位可使用同样的CommandId；一场内不淘汰历史回执。
     ***************************************************************************/
    struct Seat
    {
      ClientSequence next = 1;
      std::map<CommandId, Receipt> receipts;
    };

    BattleState state;
    ActionExecutor executor;
    std::vector<CardDefinition> cards;
    TurnManager turns;
    std::vector<PlayerSetup> baseline;
    std::map<PlayerId, Seat> seats;
    HostOrder order = 0;
    std::optional<CommandKey> waiting;
    std::optional<BattleSnapshot> published;
    std::optional<BattleStopReason> stopped;

    /***************************************************************************
      函数名称：Session
      功    能：按正确生命周期顺序建立同一场战斗的所有权。
      输入参数：initial：初始状态；config：本次操作的配置；entry：已校验的开场数据。
      返 回 值：无。
      说    明：固定地址，执行器引用state，turns引用executor。
     ***************************************************************************/
    Session(BattleState initial, TurnConfig config,
            std::vector<PlayerSetup> entry)
        : state(std::move(initial)),
          executor(state),
          cards(config.cards),
          turns(executor, std::move(config)),
          baseline(std::move(entry))
    {
      for (const auto &player : state.players)
        seats.try_emplace(player.player);
    }

    /***************************************************************************
      函数名称：Closed
      功    能：判断是否不再接受新的普通命令。
      输入参数：无。
      返 回 值：关闭或停止时true。
      说    明：重传在此检查之前处理。
     ***************************************************************************/
    bool Closed() const { return stopped || BattleLifecycle::IsClosed(state); }

    /***************************************************************************
      函数名称：Publish
      功    能：生成新版本及快照，返回本次更新帧。
      输入参数：无。
      返 回 值：新帧（包含本批真实生效事件）。
      说    明：拒绝和重传不得调用；先构造值数据，再提交公开版本。
     ***************************************************************************/
    BattleFrame Publish()
    {
      if (state.stamp.version == std::numeric_limits<BattleVersion>::max())
      {
        throw std::overflow_error("Battle version exhausted");
      }
      auto next = MakeSnapshot(state, cards, executor.pendingChoice());
      ++next.stamp.version;
      state.events.FinalizeCardChanges(state);
      auto events = state.events.BuildBatch(next.stamp);
      if (!events.empty())
        next.lastEvent = events.back().sequence;
      // 所有可分配内存的复制均在提交公开版本之前完成。
      auto saved = next;
      published = std::move(saved);
      state.stamp.version = next.stamp.version;
      state.events.CommitBatch();
      return {std::move(next), std::move(events)};
    }

    /***************************************************************************
      函数名称：FinalizeVictory
      功    能：完成胜利锁定后的结算。
      输入参数：无。
      返 回 值：完成时为 true，结算失败时为 false。
      说    明：在原出牌行为链完成收尾后处理胜利结算。
     ***************************************************************************/
    bool FinalizeVictory()
    {
      if (state.phase != BattlePhase::VictorySettlement)
        return true;
      if (!executor.canBegin())
        return false;
      executor.begin(std::make_unique<FinishVictoryAction>(baseline));
      return executor.runUntilBlocked() == ExecutorState::Idle &&
             state.phase == BattlePhase::Victory;
    }

    /***************************************************************************
      函数名称：Result
      功    能：创建当前命令的基础回执。
      输入参数：auth：房主确认的玩家身份；envelope：包含操作、序号及所见版本的命令；
                next：认证玩家、信封、下一序号。
      返 回 值：默认拒绝回执（未受理无order）。
      说    明：身份未核实时next为0。
     ***************************************************************************/
    CommandResult Result(PlayerId auth, const CommandEnvelope &envelope,
                         ClientSequence next) const
    {
      return {{envelope.observed.battle, auth, envelope.id},
              CommandState::Rejected,
              CommandError::None,
              std::nullopt,
              next,
              state.stamp.version,
              std::nullopt};
    }

    /***************************************************************************
      函数名称：RefreshWaitingReceipt
      功    能：更新原出牌缓存及本次增量回执。
      输入参数：result：上一步的处理结果；update：恢复后的最终或继续等待状态。
      返 回 值：无。
      说    明：原HostOrder保持不变；新请求ID随第二次等待更新。
     ***************************************************************************/
    void RefreshWaitingReceipt(CommandState result, BattleUpdate &update)
    {
      if (!waiting)
        return;
      auto &seat = seats.at(waiting->player);
      auto &original = seat.receipts.at(waiting->id).latest;
      original.state = result;
      original.error = CommandError::None;
      original.nextExpectedSequence = seat.next;
      original.version = state.stamp.version;
      const auto pending = executor.pendingChoice();
      original.pendingChoice =
          pending ? std::optional<ChoiceRequestId>(pending->request)
                  : std::nullopt;
      update.results.push_back(original);
      if (result != CommandState::WaitingForInput)
        waiting.reset();
    }

    /***************************************************************************
      函数名称：Stop
      功    能：停止技术故障或房间中止的战斗。
      输入参数：reason：触发处理的原因；update：本次处理产生的战斗更新。
      返 回 值：无。
      说    明：停止内部链并清除等待，不伪造游戏结果。内部故障不发布可能损坏的数据。
     ***************************************************************************/
    void Stop(BattleStopReason reason, BattleUpdate &update)
    {
      stopped = reason;
      state.events.Discard();
      executor.stopForFault(ActionFaultCode::StateInvariant);
      update.stopped = reason;
      if (reason == BattleStopReason::RoomAborted && published &&
          state.stamp.version < std::numeric_limits<BattleVersion>::max())
      {
        // 使用最近合法帧，仅移除已取消等待；不把中止后的部分链当成新游戏结算。
        auto next = *published;
        next.pendingChoice.reset();
        next.stamp.version = ++state.stamp.version;
        published = next;
        update.frame = BattleFrame{std::move(next), {}};
      }
      RefreshWaitingReceipt(CommandState::Interrupted, update);
    }
  };

  /***************************************************************************
    函数名称：BattleSystem::BattleSystem
    功    能：初始化 BattleSystem 对象，接收内容。
    输入参数：content：可信内容库。
    返 回 值：无。
    说    明：由 BattleSystem 提供，使用当前实例的状态。
   ***************************************************************************/
  BattleSystem::BattleSystem(const ContentRegistry &content)
      : content_(content) {}
  /***************************************************************************
    函数名称：BattleSystem::~BattleSystem
    功    能：结束 BattleSystem 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  BattleSystem::~BattleSystem() = default;

  /***************************************************************************
    函数名称：BattleSystem::start
    功    能：验证并从永久牌组创建真实战斗，发布首个结算点。
    输入参数：setup：房主可信入场数据。
    返 回 值：SetupError或初始BattleUpdate。
    说    明：无效配置不替换旧战斗；永久牌组为空不自动回退到starterDeck。
   ***************************************************************************/
  BattleStartResult BattleSystem::start(const BattleSetup &setup)
  {
    if ((session_ && !session_->Closed()) || setup.players.empty() ||
        setup.players.size() > 2 ||
        std::find(used_battles_.begin(), used_battles_.end(), setup.battle) !=
            used_battles_.end())
    {
      return {SetupError::InvalidParticipants, {}};
    }
    if (setup.encounter.empty() || setup.encounter.size() > 64)
    {
      return {SetupError::InvalidEncounter, {}};
    }
    BattleState initial;
    initial.stamp.battle = setup.battle;
    initial.enemyHitsAllPlayers = setup.players.size() > 1;
    if (setup.enemyScaling)
    {
      initial.enemyScalingMultiplier =
          EnemyScalingMultiplier(*setup.enemyScaling, setup.players.size());
      if (!initial.enemyScalingMultiplier)
        return {SetupError::InvalidEncounter, {}};
    }
    std::vector<SeatContentBinding> seats;
    std::vector<EnemyContentBinding> enemies;
    std::optional<TurnConfig> config;
    try
    {
      std::uint64_t entity_id = 1;
      std::uint64_t card_id = 1;
      for (const auto &entry : setup.players)
      {
        if (initial.findPlayer(entry.player))
          return {SetupError::InvalidParticipants, {}};
        if (entry.hp <= 0 || entry.maxHp <= 0 || entry.hp > entry.maxHp ||
            entry.gold < 0)
        {
          return {SetupError::InvalidStats, {}};
        }
        // 原型上限避免异常规模；空永久牌组是实际空牌组，不是缺省值。
        if (entry.permanentDeck.size() > 4096)
          return {SetupError::InvalidContent, {}};
        PlayerState player;
        player.player = entry.player;
        player.entity = EntityId{entity_id++};
        player.hp = entry.hp;
        player.maxHp = entry.maxHp;
        if (entry.potionCapacity > 6 ||
            entry.potions.size() > entry.potionCapacity ||
            std::any_of(entry.potions.begin(), entry.potions.end(), [&](auto id)
                        { return !content_.canHoldPotion(entry.character, id); }))
          return {SetupError::InvalidContent, {}};
        player.potionCharacter = entry.character;
        player.potions = entry.potions;
        player.potionCapacity = entry.potionCapacity;
        player.canGainPotion = entry.canGainPotion;
        player.sacredBark = entry.sacredBark;
        player.lizardTail = entry.lizardTail;
        std::seed_seq potionSeed{static_cast<std::uint32_t>(setup.seed),
                                 static_cast<std::uint32_t>(setup.seed >> 32),
                                 static_cast<std::uint32_t>(entry.player),
                                 0x504F544Eu};
        player.potionRandom.seed(potionSeed);
        for (const auto &deck : entry.permanentDeck)
        {
          const CardInstanceId id{card_id++};
          initial.cardInstances.push_back(
              {id, deck.definition, entry.player, deck.upgraded});
          player.piles.draw.push_back(id);
        }
        DrawSystem::SeedShuffleRandom(
            player, setup.seed,
            static_cast<std::uint32_t>(initial.players.size()));
        DrawSystem::ShuffleInitialDeck(player);
        initial.players.push_back(std::move(player));
        initial.enemyGold.AddSeat(entry.player, entry.gold);
        seats.push_back({entry.player, entry.character, entry.relics});
      }
      for (const auto id : setup.encounter)
      {
        const auto *definition = content_.findEnemy(id);
        if (!definition || definition->id != id || definition->maxHp <= 0 ||
            (definition->soloMaxHp && *definition->soloMaxHp <= 0))
        {
          return {SetupError::InvalidContent, {}};
        }
        EnemyState enemy;
        enemy.entity = EntityId{entity_id++};
        enemy.maxHp = EnemyReactions::OpeningHp(
            *definition, setup.seed, initial.enemies.size(), setup.players.size(),
            initial.enemyScalingMultiplier);
        enemy.hp = BossMechanics::IsOre(definition->mechanic) ? 0 : enemy.maxHp;
        initial.enemies.push_back(enemy);
        enemies.push_back({enemy.entity, id});
      }
      if (setup.players.size() == 2 &&
          std::any_of(
              setup.encounter.begin(), setup.encounter.end(), [&](auto id)
              { return content_.findEnemy(id)->monster == MonsterMechanic::Barrel; }))
      {
        // 双席公开开战种子不足以推导引信；同一房主和种子重开仍用同一份局部随机流。
        if (!private_monster_salt_)
        {
          std::random_device noise;
          private_monster_salt_ =
              (static_cast<std::uint64_t>(noise()) << 32) ^ noise();
        }
        initial.monsterPrivateSeed = setup.seed ^ *private_monster_salt_;
      }
      initial.nextCardInstanceId = card_id;
      config =
          ContentAssembly::Build(initial, content_, seats, enemies, setup.seed);
      if (!config)
        return {SetupError::InvalidContent, {}};
      PrioritizeOpeningCards(initial, *config);
    }
    catch (const std::exception &)
    {
      return {SetupError::InvalidContent, {}};
    }
    auto next = std::make_unique<Session>(std::move(initial), std::move(*config),
                                          setup.players);
    used_battles_.push_back(setup.battle);
    session_ = std::move(next);
    session_->state.events.Enable(content_);
    BattleUpdate update;
    try
    {
      const auto result = session_->turns.StartFirstRound();
      if (MapTurn(result).state != CommandState::Resolved ||
          !session_->FinalizeVictory())
      {
        session_->Stop(BattleStopReason::InternalFault, update);
      }
      else
      {
        update.frame = session_->Publish();
      }
    }
    catch (const std::exception &)
    {
      session_->Stop(BattleStopReason::InternalFault, update);
    }
    return {std::nullopt, std::move(update)};
  }

  /***************************************************************************
    函数名称：BattleSystem::submit
    功    能：按房主顺序验证、受理、执行和缓存命令。
    输入参数：authenticatedPlayer：经房主认证的玩家身份；envelope：认证身份与客户端信封。
    返 回 值：本次回执及可能更新的原等待回执、新帧或停止原因。
    说    明：身份/战斗/冲突/序号拒绝不占号；受理后的规则拒绝占号不升版本。
   ***************************************************************************/
  BattleUpdate BattleSystem::submit(PlayerId authenticatedPlayer,
                                    const CommandEnvelope &envelope)
  {
    BattleUpdate update;
    const auto fail_unaccepted = [&](CommandError error, ClientSequence next,
                                     BattleVersion version)
    {
      CommandResult result{
          {envelope.observed.battle, authenticatedPlayer, envelope.id},
          CommandState::Rejected,
          error,
          std::nullopt,
          next,
          version,
          std::nullopt};
      BattleUpdate rejected;
      rejected.results.push_back(result);
      return rejected;
    };
    if (!session_ || envelope.observed.battle != session_->state.stamp.battle)
    {
      return fail_unaccepted(CommandError::WrongBattle, 0, 0);
    }
    auto &s = *session_;
    auto seat_it = s.seats.find(authenticatedPlayer);
    if (authenticatedPlayer != envelope.claimedPlayer ||
        seat_it == s.seats.end())
    {
      return fail_unaccepted(CommandError::WrongPlayer, 0, s.state.stamp.version);
    }
    auto &seat = seat_it->second;
    const auto cached = seat.receipts.find(envelope.id);
    if (cached != seat.receipts.end())
    {
      if (!SameEnvelope(cached->second.original, envelope))
      {
        return fail_unaccepted(CommandError::CommandIdConflict, seat.next,
                               s.state.stamp.version);
      }
      update.results.push_back(cached->second.latest);
      return update;
    }
    if (envelope.clientSequence != seat.next)
    {
      return fail_unaccepted(envelope.clientSequence > seat.next
                                 ? CommandError::SequenceGap
                                 : CommandError::StaleSequence,
                             seat.next, s.state.stamp.version);
    }
    if (seat.next == std::numeric_limits<ClientSequence>::max() ||
        s.order == std::numeric_limits<HostOrder>::max())
    {
      s.Stop(BattleStopReason::InternalFault, update);
      return update;
    }
    // 已受理：先记录顺序和原信封，后续任何游戏规则拒绝都占用本次序号。
    auto result = s.Result(authenticatedPlayer, envelope, seat.next + 1);
    result.order = s.order + 1;
    auto &receipt =
        seat.receipts.emplace(envelope.id, Session::Receipt{envelope, result})
            .first->second;
    ++seat.next;
    ++s.order;
    DispatchResult dispatched;
    bool resumed = false;
    try
    {
      const auto pending = s.executor.pendingChoice();
      const auto *choose_cards =
          std::get_if<ChooseCardsCommand>(&envelope.command);
      const auto *choose_target =
          std::get_if<ChooseTargetCommand>(&envelope.command);
      const bool choice = choose_cards || choose_target;
      if (s.Closed())
      {
        dispatched = Reject(CommandError::BattleClosed);
      }
      else if (envelope.observed.round != s.state.stamp.round)
      {
        dispatched = Reject(CommandError::WrongRound);
      }
      else if (envelope.observed.version > s.state.stamp.version)
      {
        dispatched = Reject(CommandError::FutureVersion);
      }
      else if (pending && !choice)
      {
        dispatched = Reject(CommandError::WaitingForChoice);
      }
      else if (choice)
      {
        if (!pending || !s.waiting)
        {
          dispatched = Reject(CommandError::InvalidChoice);
        }
        else
        {
          std::vector<ChoiceOption> values;
          ChoiceRequestId request{};
          if (choose_cards)
          {
            request = choose_cards->request;
            for (const auto id : choose_cards->cards)
              values.emplace_back(id);
          }
          else
          {
            request = choose_target->request;
            for (const auto id : choose_target->targets)
              values.emplace_back(id);
          }
          // 即使空选项，也必须使用与选择域匹配的命令类型。
          if (IsCardChoiceDomain(pending->rule.domain) !=
              (choose_cards != nullptr))
          {
            dispatched = Reject(CommandError::InvalidChoice);
          }
          else
          {
            const auto reply = s.turns.ResumePlay(s.state.stamp.battle, request,
                                                  authenticatedPlayer, values);
            if (reply.reply == ChoiceReplyResult::InternalFault)
            {
              dispatched = Fault();
            }
            else if (reply.reply != ChoiceReplyResult::Accepted)
            {
              dispatched = Reject(CommandError::InvalidChoice);
            }
            else
            {
              resumed = true;
              dispatched = reply.play ? MapPlay(*reply.play) : Fault();
              if (dispatched.state == CommandState::Rejected)
                dispatched = Fault();
            }
          }
        }
      }
      else if (const auto *play =
                   std::get_if<PlayCardCommand>(&envelope.command))
      {
        dispatched = MapPlay(
            s.turns.TryPlay(authenticatedPlayer, play->card, play->targets));
      }
      else if (const auto *potion =
                   std::get_if<UsePotionCommand>(&envelope.command))
      {
        const auto *definition = content_.findPotion(potion->potion);
        dispatched =
            definition
                ? MapPlay(s.turns.UsePotion(authenticatedPlayer, *definition,
                                            potion->targets, potion->slot))
                : Reject(CommandError::InvalidChoice);
      }
      else if (std::holds_alternative<EndTurnCommand>(envelope.command))
      {
        dispatched = MapTurn(s.turns.EndTurn(authenticatedPlayer));
      }
      else
      {
        dispatched = MapTurn(s.turns.CancelEndTurn(authenticatedPlayer));
      }
      if (!dispatched.fault && dispatched.state != CommandState::Rejected)
      {
        if (!s.FinalizeVictory())
          dispatched = Fault();
        else
          update.frame = s.Publish();
      }
    }
    catch (const std::exception &)
    {
      dispatched = Fault();
    }
    result.state = dispatched.state;
    result.error = dispatched.error;
    if (dispatched.fault)
    {
      s.Stop(BattleStopReason::InternalFault, update);
    }
    else if (resumed)
    {
      // 回应本身已消费；原始出牌可能等待第二次输入。
      s.RefreshWaitingReceipt(dispatched.state, update);
      result.state = CommandState::Resolved;
    }
    else if (dispatched.state == CommandState::WaitingForInput)
    {
      s.waiting = result.key;
    }
    result.version = s.state.stamp.version;
    if (result.state == CommandState::WaitingForInput)
    {
      const auto pending = s.executor.pendingChoice();
      if (pending)
        result.pendingChoice = pending->request;
    }
    receipt.latest = result;
    update.results.insert(update.results.begin(), result);
    return update;
  }

  /***************************************************************************
    函数名称：BattleSystem::snapshot
    功    能：取得最近一次发布的战斗快照。
    输入参数：无。
    返 回 值：快照副本。
    说    明：没有可用的发布帧时抛出 logic_error。
   ***************************************************************************/
  BattleSnapshot BattleSystem::snapshot() const
  {
    if (!session_ || !session_->published)
      throw std::logic_error("No published battle");
    return *session_->published;
  }

  /***************************************************************************
    函数名称：BattleSystem::killReward
    功    能：查询胜利后指定席位的击杀收益。
    输入参数：player：玩家身份。
    返 回 值：该席位累计的收益，未胜利或席位不存在时返回空记录。
    说    明：读取生命上限、下场能量、抽牌数和额外选牌组。
   ***************************************************************************/
  KillReward BattleSystem::killReward(PlayerId player) const
  {
    if (!session_ || !session_->published ||
        session_->published->outcome != BattleOutcome::Victory)
      return {};
    const auto *seat = session_->state.findPlayer(player);
    if (!seat)
      return {};
    return {seat->earnedMaxHp, seat->nextBattleEnergy, seat->nextBattleDraw,
            seat->extraCardGroups};
  }

  /***************************************************************************
    函数名称：BattleSystem::spentLizardTail
    功    能：查询玩家在本场是否消耗了蜥蜴尾巴。
    输入参数：player：玩家身份。
    返 回 值：已有终局且该席位消耗过遗物时为 true，否则为 false。
    说    明：仅在已发布的终局之后读取标记。
   ***************************************************************************/
  bool BattleSystem::spentLizardTail(PlayerId player) const
  {
    if (!session_ || !session_->published || !session_->published->outcome)
      return false;
    const auto *actor = session_->state.findPlayer(player);
    return actor && actor->lizardTailSpent;
  }

  /***************************************************************************
    函数名称：BattleSystem::escapedGold
    功    能：查询指定场次中敌人逃跑带走的金币。
    输入参数：battle：战斗场次；player：玩家身份。
    返 回 值：指定席位的损失额，场次不匹配、未结束或已停止时为零。
    说    明：从 EnemyGold 读取最终损失。
   ***************************************************************************/
  int BattleSystem::escapedGold(BattleId battle, PlayerId player) const
  {
    if (!session_ || session_->stopped || !session_->published ||
        session_->published->stamp.battle != battle ||
        !session_->published->outcome)
      return 0;
    return session_->state.enemyGold.EscapedLoss(player);
  }

  /***************************************************************************
    函数名称：BattleSystem::debugAddGold
    功    能：为当前战斗的指定席位增加调试金币。
    输入参数：battle：战斗场次；player：玩家身份；amount：增减的金币数量。
    返 回 值：无。
    说    明：仅在场次匹配且战斗未关闭时调用 EnemyGold::AddGold。
   ***************************************************************************/
  void BattleSystem::debugAddGold(BattleId battle, PlayerId player, int amount)
  {
    if (session_ && session_->state.stamp.battle == battle &&
        !session_->Closed())
    {
      session_->state.enemyGold.AddGold(player, amount);
    }
  }

  /***************************************************************************
    函数名称：BattleSystem::debugWin
    功    能：将当前战斗推进到调试胜利结局。
    输入参数：battle：战斗场次。
    返 回 值：本次终局更新，场次不匹配或已关闭时返回空更新。
    说    明：仅处理指定的活跃战斗。
   ***************************************************************************/
  BattleUpdate BattleSystem::debugWin(BattleId battle)
  {
    BattleUpdate update;
    if (!session_ || session_->state.stamp.battle != battle || session_->Closed())
      return update;
    auto &state = session_->state;
    for (auto &enemy : state.enemies)
    {
      if (enemy.isAlive())
      {
        enemy.hp = 0;
        enemy.block = 0;
        state.events.Record(EnemyDiedEvent{enemy.entity});
      }
      if (enemy.intent)
      {
        enemy.intent.reset();
        state.events.Record(EnemyIntentChangedEvent{enemy.entity, std::nullopt});
      }
      enemy.plannedMove.reset();
    }
    state.phase = BattlePhase::VictorySettlement;
    state.events.Record(PhaseChangedEvent{state.phase, state.stamp.round});
    if (!session_->FinalizeVictory())
    {
      session_->Stop(BattleStopReason::InternalFault, update);
      return update;
    }
    update.frame = session_->Publish();
    return update;
  }

  /***************************************************************************
    函数名称：BattleSystem::pileCards
    功    能：查询指定玩家某一牌区的公开卡面。
    输入参数：player：玩家身份；zone：指定的牌区。
    返 回 值：按定义排序的卡牌视图列表，无有效席位或牌区时为空。
    说    明：先建立实例索引，再查找定义，隐藏抽牌顺序。
   ***************************************************************************/
  std::vector<CardView> BattleSystem::pileCards(PlayerId player,
                                                CardZone zone) const
  {
    std::vector<CardView> result;
    if (!session_ || !session_->published)
      return result;
    const auto *seat = session_->state.findPlayer(player);
    if (!seat)
      return result;
    const std::vector<CardInstanceId> *ids = nullptr;
    switch (zone)
    {
    case CardZone::Draw:
      ids = &seat->piles.draw;
      break;
    case CardZone::Hand:
      ids = &seat->piles.hand;
      break;
    case CardZone::Discard:
      ids = &seat->piles.discard;
      break;
    case CardZone::Exhaust:
      ids = &seat->piles.exhaust;
      break;
    default:
      return result;
    }
    const auto index = IndexCards(session_->state);
    for (const auto id : *ids)
    {
      const auto entry = index.find(static_cast<std::uint64_t>(id));
      if (entry == index.end())
        continue;
      const auto *found = entry->second;
      const auto *definition =
          FindBattleCard(session_->state, session_->cards, found->definition);
      if (!definition || (found->upgraded && !definition->upgraded))
        continue;
      const auto &form =
          found->upgraded ? *definition->upgraded : definition->base;
      result.push_back(CardCostSystem::Project(
          *found, form,
          CardCostSystem::Quote(*seat, *found, form, &session_->state)));
    }
    // 界面只展示牌堆内容，不暴露真实抽牌顺序；按定义排序。
    std::sort(result.begin(), result.end(),
              [](const CardView &a, const CardView &b)
              {
                if (a.definition != b.definition)
                  return a.definition < b.definition;
                if (a.upgraded != b.upgraded)
                  return a.upgraded < b.upgraded;
                return a.id < b.id;
              });
    return result;
  }

  /***************************************************************************
    函数名称：BattleSystem::abort
    功    能：停止匹配的活跃战斗。
    输入参数：battle：战斗场次；reason：触发处理的原因。
    返 回 值：停止更新及可能中断的命令回执。
    说    明：不能中止另一场或已结束的战斗。
   ***************************************************************************/
  BattleUpdate BattleSystem::abort(BattleId battle, BattleStopReason reason)
  {
    BattleUpdate update;
    if (session_ && session_->state.stamp.battle == battle &&
        !session_->Closed())
    {
      session_->Stop(reason, update);
    }
    return update;
  }
} // namespace cts::battle
