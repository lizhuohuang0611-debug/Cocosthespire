/***************************************************************************
  文件名称：OnlineAdventure.cpp
  功    能：实现处理联机冒险操作、房间进度和玩家资源同步。
  调用关系：OnlineLobby、OnlineLobbyTests 引用本文件的实现，
            主要使用 AdventureSave、AdventureResources、EventCatalog 中的声明。
  说    明：对应 OnlineAdventure.h 的接口，文件内辅助逻辑服务于处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
#include "Network/OnlineAdventure.h"
#include "Content/AdventureSave.h"

#include <algorithm>
#include <utility>

#include "Content/AdventureResources.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Maps/StageMap.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicPool.h"
#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"

namespace cts::network {

namespace {

using cts::content::AdventureRun;
using cts::battle::BattleId;
using cts::content::CampAction;
using cts::battle::DeckEntry;
using cts::content::EventId;
using cts::content::EventPhase;
using cts::content::EventRelicTargets;
using cts::content::EventTargets;
using cts::content::MapNodeId;
using cts::battle::PlayerId;
using cts::battle::RelicDefinitionId;
using cts::content::RoomType;

// 竞技场两轮投票的选项编号相同，用投票动作的第二个参数区分轮次。
constexpr int kArenaRematchGroup = 1;

/***************************************************************************
  函数名称：IsArenaRematch
  功    能：判断是否竞技场重赛。
  输入参数：room：房间标识。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
bool IsArenaRematch(const cts::content::EventRoom& room) {
  return room.id == EventId::T23 && room.phase == EventPhase::Rematch;
}

/***************************************************************************
  函数名称：WriteString
  功    能：写入字符串。
  输入参数：writer：用于追加编码结果的写入器；value：待处理的值。
  返 回 值：无。
  说    明：处理过程中调用 writer.U32、writer.Raw。
 ***************************************************************************/
void WriteString(cts::protocol::BinaryWriter& writer,
                 const std::string& value) {
  writer.U32(static_cast<std::uint32_t>(value.size()));
  writer.Raw(reinterpret_cast<const std::uint8_t*>(value.data()), value.size());
}

/***************************************************************************
  函数名称：ReadString
  功    能：读取字符串。
  输入参数：reader：从当前游标读取字节的读取器；limit：上限，默认为 4096。
  返 回 值：读取字符串对应的文本。
  说    明：处理过程中调用 reader.Bytes。
 ***************************************************************************/
std::string ReadString(cts::protocol::BinaryReader& reader,
                       std::size_t limit = 4096) {
  const std::vector<std::uint8_t> bytes = reader.Bytes(limit);
  return std::string(bytes.begin(), bytes.end());
}

/***************************************************************************
  函数名称：ProjectStatistics
  功    能：取得预估统计。
  输入参数：run：所属的冒险会话；players：参与本局的玩家列表。
  返 回 值：整局冒险统计，未取得结果时为空。
  说    明：处理过程中调用 run.Statistics。
 ***************************************************************************/
std::optional<cts::content::RunStatistics> ProjectStatistics(
    const AdventureRun& run,
    const std::vector<OnlinePlayerAdventureView>& players) {
  auto stats = run.Statistics();
  // 复盘无需后续遭遇和奖励的种子。
  stats.seed = 0;
  if (stats.seats.size() != players.size() ||
      (stats.active && stats.active->seats.size() != players.size()) ||
      std::any_of(stats.fights.begin(), stats.fights.end(),
                  [&](const auto& fight) {
                    return fight.seats.size() != players.size();
                  })) {
    return std::nullopt;
  }
  // 采集器可能按资源顺序存储。复盘各行及每场合计统一按房主、访客排列。
  for (std::size_t i = 0; i < players.size(); ++i) {
    const auto first = stats.seats.begin() + i;
    const auto match =
        std::find_if(first, stats.seats.end(), [&](const auto& seat) {
          return static_cast<std::uint64_t>(seat.player) == players[i].player;
        });
    if (match == stats.seats.end()) return std::nullopt;
    if (match == first) continue;
    const auto j = match - stats.seats.begin();
    std::iter_swap(first, match);
    for (auto& fight : stats.fights) std::swap(fight.seats[i], fight.seats[j]);
    if (stats.active) std::swap(stats.active->seats[i], stats.active->seats[j]);
  }
  return stats;
}

/***************************************************************************
  函数名称：WriteCards
  功    能：写入卡牌。
  输入参数：writer：用于追加编码结果的写入器；cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 writer.U32、writer.Bool。
 ***************************************************************************/
void WriteCards(cts::protocol::BinaryWriter& writer,
                const std::vector<OnlineCardRef>& cards) {
  writer.U32(static_cast<std::uint32_t>(cards.size()));
  for (const auto& card : cards) {
    writer.U32(card.definition);
    writer.Bool(card.upgraded);
  }
}

/***************************************************************************
  函数名称：ReadCards
  功    能：计算联机牌引用列表中的读取卡牌。
  输入参数：reader：从当前游标读取字节的读取器；limit：上限，默认为 4096。
  返 回 值：联机牌引用列表。
  说    明：处理过程中调用 reader.CollectionSize、reader.Ok、reader.Remaining。
 ***************************************************************************/
std::vector<OnlineCardRef> ReadCards(cts::protocol::BinaryReader& reader,
                                     std::uint32_t limit = 4096) {
  std::vector<OnlineCardRef> cards;
  const std::uint32_t count = reader.CollectionSize();
  if (!reader.Ok() || count > limit || count > reader.Remaining() / 5) {
    reader.Fail();
    return cards;
  }
  cards.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    OnlineCardRef card;
    card.definition = reader.U32();
    card.upgraded = reader.Bool();
    cards.push_back(card);
  }
  return cards;
}

/***************************************************************************
  函数名称：WriteRelicChoices
  功    能：写入遗物选择。
  输入参数：writer：用于追加编码结果的写入器；choices：选择项。
  返 回 值：无。
  说    明：处理过程中调用 writer.U32、writer.U64、writer.I32。
 ***************************************************************************/
void WriteRelicChoices(cts::protocol::BinaryWriter& writer,
                       const std::vector<OnlineRelicChoiceView>& choices) {
  writer.U32(static_cast<std::uint32_t>(choices.size()));
  for (const auto& choice : choices) {
    writer.U64(choice.id);
    writer.I32(choice.price);
    writer.Bool(choice.taken);
  }
}

/***************************************************************************
  函数名称：ReadRelicChoices
  功    能：读取遗物选择。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：联机遗物选择视图列表。
  说    明：处理过程中调用 reader.CollectionSize、reader.Ok、reader.Fail。
 ***************************************************************************/
std::vector<OnlineRelicChoiceView> ReadRelicChoices(
    cts::protocol::BinaryReader& reader) {
  std::vector<OnlineRelicChoiceView> choices;
  const std::uint32_t count = reader.CollectionSize();
  if (!reader.Ok() || count > 256) {
    reader.Fail();
    return choices;
  }
  choices.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    OnlineRelicChoiceView choice;
    choice.id = reader.U64();
    choice.price = reader.I32();
    choice.taken = reader.Bool();
    choices.push_back(choice);
  }
  return choices;
}

/***************************************************************************
  函数名称：WriteAncientTargets
  功    能：写入先古遗物目标集合。
  输入参数：writer：用于追加编码结果的写入器；player：玩家席位标识。
  返 回 值：无。
  说    明：处理过程中调用 writeSlots、writer.U32、WriteCards。
 ***************************************************************************/
void WriteAncientTargets(cts::protocol::BinaryWriter& writer,
                         const OnlinePlayerAdventureView& player) {
  const auto writeSlots = [&](const std::vector<std::size_t>& slots) {
    writer.U32(static_cast<std::uint32_t>(slots.size()));
    for (const auto slot : slots) writer.U32(static_cast<std::uint32_t>(slot));
  };
  writeSlots(player.ancientStarterTargets);
  writeSlots(player.ancientSelectedStarters);
  writer.U32(static_cast<std::uint32_t>(player.ancientCardGroups.size()));
  for (const auto& cards : player.ancientCardGroups) WriteCards(writer, cards);
  writer.U32(static_cast<std::uint32_t>(player.ancientCardPicks.size()));
  for (const auto pick : player.ancientCardPicks) writer.I32(pick);
  writer.Bool(player.ancientCanSkipCardGroups);
  writer.Bool(player.ancientReady);
  WriteCards(writer, player.ancientGifts);
  writer.U64(player.ancientShownRelic);
}

/***************************************************************************
  函数名称：ReadAncientTargets
  功    能：读取先古遗物目标集合。
  输入参数：reader：从当前游标读取字节的读取器；player：玩家席位标识，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 readSlots、reader.CollectionSize、reader.Ok。
 ***************************************************************************/
bool ReadAncientTargets(cts::protocol::BinaryReader& reader,
                        OnlinePlayerAdventureView& player) {
  const auto readSlots = [&](std::vector<std::size_t>& slots,
                             std::size_t limit) {
    const auto count = reader.CollectionSize();
    if (!reader.Ok() || count > limit ||
        count > reader.Remaining() / sizeof(std::uint32_t))
      return false;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto slot = reader.U32();
      if (slot >= player.deckCards.size() ||
          std::find(slots.begin(), slots.end(), slot) != slots.end())
        return false;
      slots.push_back(slot);
    }
    return reader.Ok();
  };
  if (!readSlots(player.ancientStarterTargets,
                 std::min<std::size_t>(64, player.deckCards.size())) ||
      !readSlots(player.ancientSelectedStarters,
                 player.ancientStarterTargets.size()))
    return false;
  for (const auto slot : player.ancientSelectedStarters) {
    if (std::find(player.ancientStarterTargets.begin(),
                  player.ancientStarterTargets.end(),
                  slot) == player.ancientStarterTargets.end())
      return false;
  }
  const auto groups = reader.CollectionSize();
  if (!reader.Ok() || groups > 4) return false;
  for (std::uint32_t i = 0; i < groups; ++i) {
    auto cards = ReadCards(reader, 3);
    if (!reader.Ok() || cards.size() != 3 ||
        std::any_of(cards.begin(), cards.end(),
                    [](const auto& card) { return card.definition == 0; }))
      return false;
    player.ancientCardGroups.push_back(std::move(cards));
  }
  const auto picks = reader.CollectionSize();
  if (!reader.Ok() || picks != groups) return false;
  for (std::uint32_t i = 0; i < picks; ++i) {
    const int pick = reader.I32();
    if (pick < -2 || pick > 2) return false;
    player.ancientCardPicks.push_back(pick);
  }
  player.ancientCanSkipCardGroups = reader.Bool();
  if (!player.ancientCanSkipCardGroups &&
      std::count(player.ancientCardPicks.begin(), player.ancientCardPicks.end(),
                 -1))
    return false;
  player.ancientReady = reader.Bool();
  player.ancientGifts = ReadCards(reader, 64);
  player.ancientShownRelic = reader.U64();
  return reader.Ok();
}

/***************************************************************************
  函数名称：WritePlayerView
  功    能：写入玩家视图。
  输入参数：writer：用于追加编码结果的写入器；player：玩家席位标识。
  返 回 值：无。
  说    明：处理过程中调用 writer.U64、writer.I32、writer.Bool。
 ***************************************************************************/
void WritePlayerView(cts::protocol::BinaryWriter& writer,
                     const OnlinePlayerAdventureView& player) {
  writer.U64(player.player);
  writer.I32(player.hp);
  writer.I32(player.maxHp);
  writer.I32(player.gold);
  writer.I32(player.deckSize);
  writer.I32(player.vote);
  writer.Bool(player.done);
  WriteCards(writer, player.cards);
  WriteCards(writer, player.deckCards);
  WriteRelicChoices(writer, player.relicChoices);
  writer.U32(static_cast<std::uint32_t>(player.shopCards.size()));
  for (const auto& item : player.shopCards) {
    writer.U32(item.card.definition);
    writer.Bool(item.card.upgraded);
    writer.I32(item.price);
    writer.Bool(item.sold);
  }
  writer.U32(static_cast<std::uint32_t>(player.shopPotions.size()));
  for (const auto& item : player.shopPotions) {
    writer.U32(item.potion);
    writer.I32(item.price);
    writer.Bool(item.sold);
  }
  writer.I32(player.removalPrice);
  writer.U32(static_cast<std::uint32_t>(player.shopRelicCopyTargets.size()));
  for (const int index : player.shopRelicCopyTargets) {
    writer.U32(static_cast<std::uint32_t>(index));
  }
  writer.U32(player.character);
  writer.Bool(player.characterConfirmed);
  writer.U64(player.ancientId);
  writer.Bool(player.ancientConfirmed);
  writer.I32(player.ancientSelection);
  writer.U32(static_cast<std::uint32_t>(player.ancientChoices.size()));
  for (const auto& choice : player.ancientChoices) {
    writer.U64(choice.id);
    WriteString(writer, choice.name);
    WriteString(writer, choice.effect);
    writer.I32(choice.hpCost);
    writer.I32(choice.maxHpCost);
    writer.I32(choice.starterCount);
  }
  WriteAncientTargets(writer, player);
  writer.U32(static_cast<std::uint32_t>(player.relics.size()));
  for (const auto relic : player.relics) {
    writer.U64(relic);
  }
  writer.U32(static_cast<std::uint32_t>(player.potions.size()));
  for (const auto potion : player.potions) {
    writer.U32(potion);
  }
  writer.I32(player.potionCapacity);
  writer.Bool(player.canGainPotion);
  writer.U64(player.potionToken);
  writer.U32(player.potionReward);
  writer.U8(player.potionRewardSource
                ? static_cast<std::uint8_t>(*player.potionRewardSource)
                : 0);
  writer.U32(static_cast<std::uint32_t>(player.eventTradeCandidates.size()));
  for (const auto id : player.eventTradeCandidates) {
    writer.U32(static_cast<std::uint32_t>(id));
  }
  writer.I32(player.rewardCardGroup);
  writer.U32(static_cast<std::uint32_t>(player.cardNotices.size()));
  for (const auto& notice : player.cardNotices) {
    writer.U8(static_cast<std::uint8_t>(notice.source));
    writer.U32(notice.card.definition);
    writer.Bool(notice.card.upgraded);
    writer.Bool(notice.previous.has_value());
    if (notice.previous) {
      writer.U32(notice.previous->definition);
      writer.Bool(notice.previous->upgraded);
    }
  }
  writer.U32(static_cast<std::uint32_t>(player.bossStampTargets.size()));
  for (const auto index : player.bossStampTargets) {
    writer.U32(static_cast<std::uint32_t>(index));
  }
  writer.I32(player.eventTargetOption);
  writer.U32(static_cast<std::uint32_t>(player.eventTargetMin));
  writer.U32(static_cast<std::uint32_t>(player.eventTargetMax));
  const auto writeTargets = [&](const std::vector<std::size_t>& slots) {
    writer.U32(static_cast<std::uint32_t>(slots.size()));
    for (const auto slot : slots) writer.U32(static_cast<std::uint32_t>(slot));
  };
  writeTargets(player.eventTargetSlots);
  writeTargets(player.bossEditableTargets);
}

/***************************************************************************
  函数名称：ReadPlayerView
  功    能：读取玩家视图。
  输入参数：reader：从当前游标读取字节的读取器。
  返 回 值：联机玩家冒险视图。
  说    明：处理过程中调用 reader.U64、reader.I32、reader.Bool。
 ***************************************************************************/
OnlinePlayerAdventureView ReadPlayerView(cts::protocol::BinaryReader& reader) {
  OnlinePlayerAdventureView player;
  player.player = reader.U64();
  player.hp = reader.I32();
  player.maxHp = reader.I32();
  player.gold = reader.I32();
  player.deckSize = reader.I32();
  player.vote = reader.I32();
  player.done = reader.Bool();
  player.cards = ReadCards(reader);
  player.deckCards = ReadCards(reader);
  player.relicChoices = ReadRelicChoices(reader);
  const std::uint32_t cardCount = reader.CollectionSize();
  if (!reader.Ok() || cardCount > 256) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < cardCount; ++i) {
    OnlineShopCardView item;
    item.card.definition = reader.U32();
    item.card.upgraded = reader.Bool();
    item.price = reader.I32();
    item.sold = reader.Bool();
    player.shopCards.push_back(item);
  }
  const std::uint32_t potionCount = reader.CollectionSize();
  if (!reader.Ok() || potionCount > 256) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < potionCount; ++i) {
    OnlineShopPotionView item;
    item.potion = reader.U32();
    item.price = reader.I32();
    item.sold = reader.Bool();
    player.shopPotions.push_back(item);
  }
  player.removalPrice = reader.I32();
  const auto copyTargetCount = reader.CollectionSize();
  if (!reader.Ok() || copyTargetCount > player.deckCards.size() ||
      copyTargetCount > reader.Remaining() / sizeof(std::uint32_t)) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < copyTargetCount; ++i) {
    const auto index = reader.U32();
    if (index >= player.deckCards.size() ||
        (!player.shopRelicCopyTargets.empty() &&
         index <=
             static_cast<std::uint32_t>(player.shopRelicCopyTargets.back()))) {
      reader.Fail();
      return player;
    }
    player.shopRelicCopyTargets.push_back(static_cast<int>(index));
  }
  player.character = reader.U32();
  player.characterConfirmed = reader.Bool();
  player.ancientId = reader.U64();
  player.ancientConfirmed = reader.Bool();
  player.ancientSelection = reader.I32();
  const std::uint32_t ancientCount = reader.CollectionSize();
  if (!reader.Ok() || ancientCount > 16) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < ancientCount; ++i) {
    OnlineAncientChoiceView choice;
    choice.id = reader.U64();
    choice.name = ReadString(reader);
    choice.effect = ReadString(reader);
    choice.hpCost = reader.I32();
    choice.maxHpCost = reader.I32();
    choice.starterCount = reader.I32();
    player.ancientChoices.push_back(choice);
  }
  if (!ReadAncientTargets(reader, player)) {
    reader.Fail();
    return player;
  }
  const std::uint32_t relicCount = reader.CollectionSize();
  if (!reader.Ok() || relicCount > 256) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < relicCount; ++i) {
    player.relics.push_back(reader.U64());
  }
  const std::uint32_t heldPotionCount = reader.CollectionSize();
  if (!reader.Ok() || heldPotionCount > 64) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < heldPotionCount; ++i) {
    player.potions.push_back(reader.U32());
  }
  player.potionCapacity = reader.I32();
  player.canGainPotion = reader.Bool();
  player.potionToken = reader.U64();
  player.potionReward = reader.U32();
  const auto source = reader.U8();
  if (source >
          static_cast<std::uint8_t>(cts::content::PotionRewardSource::Relic) ||
      (player.potionReward != 0 && (!source || !player.potionToken)) ||
      (source && !player.potionReward)) {
    reader.Fail();
    return player;
  }
  if (source)
    player.potionRewardSource =
        static_cast<cts::content::PotionRewardSource>(source);
  const std::uint32_t candidateCount = reader.CollectionSize();
  if (!reader.Ok() ||
      candidateCount > reader.Remaining() / sizeof(std::uint32_t)) {
    reader.Fail();
    return player;
  }
  player.eventTradeCandidates.reserve(candidateCount);
  for (std::uint32_t i = 0; i < candidateCount; ++i) {
    player.eventTradeCandidates.push_back(RelicDefinitionId{reader.U32()});
  }
  player.rewardCardGroup = reader.I32();
  const auto noticeCount = reader.CollectionSize();
  // 潘多拉可替换全部 4096 个牌位。每对变化占 12 字节，两席完整历史仍能放入一帧。
  constexpr auto kMaxCardNotices = 8192u;
  if (!reader.Ok() || noticeCount > kMaxCardNotices ||
      noticeCount > reader.Remaining() / 7) {
    reader.Fail();
    return player;
  }
  player.cardNotices.reserve(noticeCount);
  for (std::uint32_t i = 0; i < noticeCount; ++i) {
    const auto source = reader.U8();
    if (source > static_cast<std::uint8_t>(OnlineCardNoticeSource::ShopRelic)) {
      reader.Fail();
      return player;
    }
    OnlineEventCardNotice notice{{reader.U32(), reader.Bool()},
                                 std::nullopt,
                                 static_cast<OnlineCardNoticeSource>(source)};
    if (reader.Bool())
      notice.previous = OnlineCardRef{reader.U32(), reader.Bool()};
    if (!notice.card.definition ||
        (notice.previous && !notice.previous->definition))
      reader.Fail();
    player.cardNotices.push_back(notice);
  }
  const auto stampCount = reader.CollectionSize();
  if (!reader.Ok() || stampCount > player.deckCards.size() ||
      stampCount > reader.Remaining() / sizeof(std::uint32_t)) {
    reader.Fail();
    return player;
  }
  for (std::uint32_t i = 0; i < stampCount; ++i) {
    const auto index = reader.U32();
    if (index >= player.deckCards.size() ||
        (!player.bossStampTargets.empty() &&
         index <= player.bossStampTargets.back())) {
      reader.Fail();
      return player;
    }
    player.bossStampTargets.push_back(index);
  }
  player.eventTargetOption = reader.I32();
  player.eventTargetMin = reader.U32();
  player.eventTargetMax = reader.U32();
  const auto readTargets = [&](std::vector<std::size_t>& slots) {
    const auto count = reader.CollectionSize();
    if (!reader.Ok() || count > player.deckCards.size() ||
        count > reader.Remaining() / sizeof(std::uint32_t))
      return false;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto slot = reader.U32();
      if (slot >= player.deckCards.size() ||
          (!slots.empty() && slot <= slots.back()))
        return false;
      slots.push_back(slot);
    }
    return reader.Ok();
  };
  if (!readTargets(player.eventTargetSlots) ||
      !readTargets(player.bossEditableTargets) ||
      player.eventTargetOption < -1 || player.eventTargetMax > 2 ||
      player.eventTargetMin > player.eventTargetMax ||
      (player.eventTargetOption >= 0 ? player.eventTargetMax == 0
                                     : (player.eventTargetMax != 0 ||
                                        !player.eventTargetSlots.empty()))) {
    reader.Fail();
  }
  return player;
}

/***************************************************************************
  类型名称：EventDeckPrompt
  功    能：保存事件牌组提示相关的选项、规则。
  说    明：包含 option、rule 字段。
 ***************************************************************************/
struct EventDeckPrompt {
  int option = -1;
  cts::content::EventTargetRule rule;
};

/***************************************************************************
  函数名称：EventDeckPromptFor
  功    能：取得事件牌组提示对应。
  输入参数：room：房间标识；player：玩家冒险数据；duo：是否双人。
  返 回 值：事件牌组提示。
  说    明：处理过程中调用 cts::content::EventTargetRuleFor。
 ***************************************************************************/
EventDeckPrompt EventDeckPromptFor(const cts::content::EventRoom& room,
                                   const cts::content::EventPlayer& player,
                                   bool duo) {
  if (room.id == EventId::T27 ||
      (room.phase != EventPhase::Chosen && room.phase != EventPhase::Reward))
    return {};
  auto option = room.choice;
  if (!option) {
    const auto vote = room.votes.find(player.player);
    if (vote == room.votes.end()) return {};
    option = vote->second;
  }
  const auto rule = cts::content::EventTargetRuleFor(
      room.id, *option, room.victoryRound, player, duo);
  return rule.deck == cts::content::EventDeckTargetMode::None
             ? EventDeckPrompt{}
             : EventDeckPrompt{static_cast<int>(*option), rule};
}

/***************************************************************************
  函数名称：HasEventDeckPrompt
  功    能：检查是否存在事件牌组提示。
  输入参数：room：房间标识；players：参与本局的玩家列表。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
bool HasEventDeckPrompt(const cts::content::EventRoom& room,
                        const std::vector<cts::content::EventPlayer>& players) {
  return std::any_of(players.begin(), players.end(), [&](const auto& player) {
    return EventDeckPromptFor(room, player, players.size() == 2).option >= 0;
  });
}

/***************************************************************************
  函数名称：StrictlyIncreasing
  功    能：严格递增。
  输入参数：targets：按选择顺序提供的目标集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool StrictlyIncreasing(const std::vector<std::size_t>& targets) {
  for (std::size_t i = 1; i < targets.size(); ++i)
    if (targets[i - 1] >= targets[i]) return false;
  return true;
}

/***************************************************************************
  函数名称：BossEditable
  功    能：首领可编辑。
  输入参数：entry：当前记录。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 cts::content::FindCardInfo、cts::content::CanRemoveEventCard。
 ***************************************************************************/
bool BossEditable(const DeckEntry& entry) {
  const auto* card = cts::content::FindCardInfo(entry.definition);
  return card && card->pool != cts::content::CardPool::Event &&
         card->pool != cts::content::CardPool::Special &&
         card->rarity != cts::content::Rarity::Special &&
         cts::content::CanRemoveEventCard(entry);
}

constexpr auto kBossStamp =
    cts::content::BossRelicId(cts::content::StageBoss::Mirror, 3);
constexpr auto kBossAstrolabe = cts::content::GeneralBossRelicId(12);
constexpr auto kBossCage = cts::content::GeneralBossRelicId(14);
constexpr auto kBossPandora = cts::content::GeneralBossRelicId(15);

/***************************************************************************
  函数名称：ToCardRef
  功    能：转为牌引用。
  输入参数：card：牌组条目。
  返 回 值：联机牌引用。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
OnlineCardRef ToCardRef(const DeckEntry& card) {
  return {static_cast<std::uint32_t>(card.definition), card.upgraded};
}

/***************************************************************************
  函数名称：CanCopyShopDeckPosition
  功    能：判断能否复制商店牌组位置。
  输入参数：player：玩家冒险数据；index：目标索引。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 cts::content::CanCopyRelicDeckCard。
 ***************************************************************************/
bool CanCopyShopDeckPosition(const cts::content::EventPlayer& player,
                             std::size_t index) {
  return player.hp > 0 && player.canAddCard && index < player.deck.size() &&
         cts::content::CanCopyRelicDeckCard(player.deck[index]);
}

/***************************************************************************
  函数名称：ToCardRefs
  功    能：转为牌引用。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：联机牌引用列表。
  说    明：处理过程中调用 ToCardRef。
 ***************************************************************************/
std::vector<OnlineCardRef> ToCardRefs(const std::vector<DeckEntry>& cards) {
  std::vector<OnlineCardRef> result;
  result.reserve(cards.size());
  for (const auto& card : cards) {
    result.push_back(ToCardRef(card));
  }
  return result;
}

/***************************************************************************
  函数名称：UsesPotionToken
  功    能：使用药水令牌。
  输入参数：type：要处理的类别。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
bool UsesPotionToken(OnlineAdventureActionType type) {
  return type == OnlineAdventureActionType::ChoosePotionReward ||
         type == OnlineAdventureActionType::UseAdventurePotion ||
         type == OnlineAdventureActionType::DiscardAdventurePotion ||
         type == OnlineAdventureActionType::ShopBuyPotion;
}

}  // namespace

/***************************************************************************
  函数名称：OnlineAdventureFlow::FlowRandom::uniformIndex
  功    能：在指定范围内均匀抽取索引。
  输入参数：count：本次处理的数量。
  返 回 值：大于等于零且小于 count 的索引。
  说    明：处理过程中调用 distribution。
 ***************************************************************************/
std::uint32_t OnlineAdventureFlow::FlowRandom::uniformIndex(
    std::uint32_t count) {
  if (count == 0) {
    return 0;
  }
  std::uniform_int_distribution<std::uint32_t> distribution(0, count - 1);
  return distribution(engine_);
}

/***************************************************************************
  函数名称：EncodeOnlineAdventureAction
  功    能：编码联机冒险行为。
  输入参数：action：待执行的行为。
  返 回 值：字节列表。
  说    明：处理过程中调用 writer.U8、writer.I32、writer.U64。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeOnlineAdventureAction(
    const OnlineAdventureAction& action) {
  cts::protocol::BinaryWriter writer;
  writer.U8(static_cast<std::uint8_t>(action.type));
  writer.I32(action.arg);
  writer.I32(action.arg2);
  writer.U64(action.requestId);
  if (UsesPotionToken(action.type)) writer.U64(action.potionToken);
  if (action.type == OnlineAdventureActionType::ConfirmEventTargets ||
      action.type == OnlineAdventureActionType::ConfirmBossRelicTargets) {
    writer.U32(static_cast<std::uint32_t>(action.targets.size()));
    for (const auto index : action.targets)
      writer.U32(static_cast<std::uint32_t>(index));
  }
  return writer.Take();
}

/***************************************************************************
  函数名称：DecodeOnlineAdventureAction
  功    能：解码联机冒险行为。
  输入参数：bytes：待处理的字节序列；action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 reader.U8、reader.Ok、reader.I32。
 ***************************************************************************/
bool DecodeOnlineAdventureAction(const std::vector<std::uint8_t>& bytes,
                                 OnlineAdventureAction& action) {
  cts::protocol::BinaryReader reader(bytes.data(), bytes.size());
  const std::uint8_t type = reader.U8();
  if (!reader.Ok() ||
      type > static_cast<std::uint8_t>(
                 OnlineAdventureActionType::DiscardAdventurePotion)) {
    return false;
  }
  OnlineAdventureAction decoded;
  decoded.type = static_cast<OnlineAdventureActionType>(type);
  decoded.arg = reader.I32();
  decoded.arg2 = reader.I32();
  decoded.requestId = reader.U64();
  if (UsesPotionToken(decoded.type)) {
    decoded.potionToken = reader.U64();
    if (!decoded.potionToken) return false;
  }
  if (decoded.type == OnlineAdventureActionType::ConfirmEventTargets ||
      decoded.type == OnlineAdventureActionType::ConfirmBossRelicTargets) {
    const std::uint32_t limit =
        decoded.type == OnlineAdventureActionType::ConfirmEventTargets ? 2 : 3;
    const auto count = reader.CollectionSize();
    if (!reader.Ok() || count > limit ||
        reader.Remaining() != count * sizeof(std::uint32_t))
      return false;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto index = reader.U32();
      if (index >= 4096 ||
          (!decoded.targets.empty() && index <= decoded.targets.back()))
        return false;
      decoded.targets.push_back(index);
    }
  }
  if (!reader.Ok() || reader.Remaining() != 0) return false;
  action = std::move(decoded);
  return true;
}

/***************************************************************************
  函数名称：EncodeOnlineAdventureView
  功    能：编码联机冒险视图。
  输入参数：view：待补充的公开视图。
  返 回 值：字节列表。
  说    明：处理过程中调用 writer.U64、writer.U8、writer.I32。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeOnlineAdventureView(
    const OnlineAdventureView& view) {
  cts::protocol::BinaryWriter writer;
  writer.U64(view.revision);
  writer.U8(static_cast<std::uint8_t>(view.phase));
  writer.I32(view.stage);
  writer.I32(view.floor);
  writer.I32(view.current);
  writer.Bool(view.finalMap);
  writer.Bool(view.won);
  writer.Bool(view.defeated);
  WriteString(writer, view.message);
  writer.U32(static_cast<std::uint32_t>(view.nodes.size()));
  for (const auto& node : view.nodes) {
    writer.I32(node.id);
    writer.I32(node.floor);
    writer.I32(node.column);
    writer.U8(static_cast<std::uint8_t>(node.type));
    writer.Bool(node.visited);
    writer.U32(static_cast<std::uint32_t>(node.next.size()));
    for (const int next : node.next) {
      writer.I32(next);
    }
  }
  writer.U32(static_cast<std::uint32_t>(view.available.size()));
  for (const int node : view.available) {
    writer.I32(node);
  }
  writer.U32(static_cast<std::uint32_t>(view.players.size()));
  for (const auto& player : view.players) {
    WritePlayerView(writer, player);
  }
  WriteString(writer, view.eventName);
  writer.U32(static_cast<std::uint32_t>(view.eventOptions.size()));
  for (const auto& option : view.eventOptions) {
    WriteString(writer, option);
  }
  writer.I32(view.eventDecision);
  writer.I32(view.eventChoice);
  writer.I32(view.eventGroup);
  writer.I32(view.drawChosen);
  writer.Bool(view.eventTrade);
  const auto statistics =
      view.statistics
          ? cts::content::EncodeRunStatistics(
                *view.statistics,
                cts::content::RunStatisticsEncoding::OnlineProjection)
          : std::string{};
  if (statistics.size() <= cts::content::kMaxStatisticsBytes) {
    WriteString(writer, statistics);
  } else {
    writer.U32(0);
  }
  return writer.Take();
}

/***************************************************************************
  函数名称：DecodeOnlineAdventureView
  功    能：解码联机冒险视图。
  输入参数：bytes：待处理的字节序列；view：待补充的公开视图。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 reader.U64、reader.U8、reader.Ok。
 ***************************************************************************/
bool DecodeOnlineAdventureView(const std::vector<std::uint8_t>& bytes,
                               OnlineAdventureView& view) {
  cts::protocol::BinaryReader reader(bytes.data(), bytes.size());
  view = OnlineAdventureView{};
  view.revision = reader.U64();
  const std::uint8_t phase = reader.U8();
  if (!reader.Ok() ||
      phase > static_cast<std::uint8_t>(OnlineAdventurePhase::RewardPotion)) {
    return false;
  }
  view.phase = static_cast<OnlineAdventurePhase>(phase);
  view.stage = reader.I32();
  view.floor = reader.I32();
  view.current = reader.I32();
  view.finalMap = reader.Bool();
  view.won = reader.Bool();
  view.defeated = reader.Bool();
  view.message = ReadString(reader);
  const std::uint32_t nodeCount = reader.CollectionSize();
  if (!reader.Ok() || nodeCount > 256) {
    return false;
  }
  for (std::uint32_t i = 0; i < nodeCount; ++i) {
    OnlineMapNodeView node;
    node.id = reader.I32();
    node.floor = reader.I32();
    node.column = reader.I32();
    node.type = static_cast<RoomType>(reader.U8());
    node.visited = reader.Bool();
    const std::uint32_t nextCount = reader.CollectionSize();
    if (!reader.Ok() || nextCount > 256) {
      return false;
    }
    for (std::uint32_t j = 0; j < nextCount; ++j) {
      node.next.push_back(reader.I32());
    }
    view.nodes.push_back(node);
  }
  const std::uint32_t availableCount = reader.CollectionSize();
  if (!reader.Ok() || availableCount > 256) {
    return false;
  }
  for (std::uint32_t i = 0; i < availableCount; ++i) {
    view.available.push_back(reader.I32());
  }
  const std::uint32_t playerCount = reader.CollectionSize();
  if (!reader.Ok() || playerCount > 8) {
    return false;
  }
  for (std::uint32_t i = 0; i < playerCount; ++i) {
    view.players.push_back(ReadPlayerView(reader));
  }
  view.eventName = ReadString(reader);
  const std::uint32_t optionCount = reader.CollectionSize();
  if (!reader.Ok() || optionCount > 32) {
    return false;
  }
  for (std::uint32_t i = 0; i < optionCount; ++i) {
    view.eventOptions.push_back(ReadString(reader));
  }
  view.eventDecision = reader.I32();
  view.eventChoice = reader.I32();
  view.eventGroup = reader.I32();
  view.drawChosen = reader.I32();
  view.eventTrade = reader.Bool();
  const auto statistics = ReadString(reader, cts::content::kMaxStatisticsBytes);
  if (!reader.Ok() || reader.Remaining() != 0) return false;
  if (statistics.empty()) return true;

  auto decoded = cts::content::DecodeRunStatistics(
      statistics, cts::content::RunStatisticsEncoding::OnlineProjection);
  if (!decoded || decoded->seats.size() != view.players.size()) return false;
  for (std::size_t i = 0; i < view.players.size(); ++i) {
    if (static_cast<std::uint64_t>(decoded->seats[i].player) !=
        view.players[i].player)
      return false;
  }
  view.statistics = std::move(decoded);
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::OnlineAdventureFlow
  功    能：初始化 OnlineAdventureFlow 对象，接收执行、种子。
  输入参数：run：所属的冒险会话；seed：用于复现随机序列的种子。
  返 回 值：无。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
OnlineAdventureFlow::OnlineAdventureFlow(AdventureRun& run, std::uint64_t seed)
    : run_(run),
      seed_(seed),
      routeRandom_(seed ^ 0x5A17C0DE12345678ULL),
      stage_(run.Rooms().Rooms().Map().stage) {}

/***************************************************************************
  函数名称：OnlineAdventureFlow::Initialize
  功    能：初始化本次联机冒险的展示进度。
  输入参数：startingNotices：开始通知。
  返 回 值：无。
  说    明：接收已有卡牌通知，清空访问记录并进入地图阶段。
 ***************************************************************************/
void OnlineAdventureFlow::Initialize(OnlineCardNoticeHistory startingNotices) {
  cardNotices_ = std::move(startingNotices);
  visited_.clear();
  current_ = -1;
  stage_ = run_.Rooms().Rooms().Map().stage;
  phase_ = OnlineAdventurePhase::Map;
  message_.clear();
  randomDraws_ = 0;
  routeRandom_.seed(seed_ ^ 0x5A17C0DE12345678ULL);
  roomEntry_.reset();
  nextBattleId_ = 1;
  battleSeeds_.clear();
  pendingBattle_.reset();
  activeBattle_.reset();
  ResetRoomState();
  BeginPotionRewards(cts::content::PotionRewardSource::Starting);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::Touch
  功    能：标记联机冒险状态已更新。
  输入参数：无。
  返 回 值：无。
  说    明：递增修订号，供后续同步识别新状态。
 ***************************************************************************/
void OnlineAdventureFlow::Touch() { ++revision_; }

/***************************************************************************
  函数名称：OnlineAdventureFlow::SetMessage
  功    能：设置协议消息。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：处理过程中调用 Touch。
 ***************************************************************************/
void OnlineAdventureFlow::SetMessage(const std::string& message) {
  message_ = message;
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ResetRoomState
  功    能：重置房间状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 RotatePotionToken。
 ***************************************************************************/
void OnlineAdventureFlow::ResetRoomState() {
  mapVotes_[0] = -1;
  mapVotes_[1] = -1;
  drawChosen_ = -1;
  for (int i = 0; i < 2; ++i) {
    cardOffers_[i].clear();
    rewardPending_[i] = false;
    rewardDone_[i] = false;
    potionRewards_[i].reset();
    RotatePotionToken(i);
    relicChoices_[i].clear();
    relicDone_[i] = false;
    bossChoices_[i].clear();
    bossDone_[i] = false;
    campDone_[i] = false;
    shopLeft_[i] = false;
    shopCards_[i].clear();
    shopPotions_[i].clear();
    removalPrice_[i] = 0;
    eventCards_[i].clear();
    eventHasOffer_[i] = false;
    eventCardDone_[i] = false;
    eventTradeSelections_[i].reset();
    eventTargetSelections_[i].reset();
  }
  eventId_.reset();
  eventGroup_ = 0;
  activeBattle_.reset();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::SeatIndex
  功    能：取得席位索引。
  输入参数：player：玩家身份。
  返 回 值：席位索引。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
int OnlineAdventureFlow::SeatIndex(PlayerId player) const {
  return player == PlayerId{1} ? 0 : (player == PlayerId{2} ? 1 : -1);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::SeatPlayer
  功    能：取得席位玩家。
  输入参数：index：目标索引。
  返 回 值：对应的玩家席位编号。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
PlayerId OnlineAdventureFlow::SeatPlayer(int index) const {
  return index == 0 ? PlayerId{1} : PlayerId{2};
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::AvailableNodes
  功    能：取得可用节点。
  输入参数：无。
  返 回 值：数值列表。
  说    明：处理过程中调用 run_.Rooms。
 ***************************************************************************/
std::vector<int> OnlineAdventureFlow::AvailableNodes() const {
  std::vector<int> available;
  const auto& map = run_.Rooms().Rooms().Map();
  if (current_ < 0 || static_cast<std::size_t>(current_) >= map.nodes.size()) {
    for (std::size_t i = 0; i < map.nodes.size(); ++i) {
      if (map.nodes[i].floor == 1) {
        available.push_back(static_cast<int>(i));
      }
    }
    return available;
  }
  for (const MapNodeId next :
       map.nodes[static_cast<std::size_t>(current_)].next) {
    if (next < map.nodes.size() &&
        visited_.count(static_cast<int>(next)) == 0) {
      available.push_back(static_cast<int>(next));
    }
  }
  return available;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RequestBattle
  功    能：请求战斗。
  输入参数：无。
  返 回 值：无。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
void OnlineAdventureFlow::RequestBattle() {
  const auto id = BattleId{nextBattleId_};
  ++nextBattleId_;
  pendingBattle_ = protocol::BattleId{static_cast<std::uint64_t>(id)};
  activeBattle_ = id;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::NextRandomBit
  功    能：取得下一项随机位。
  输入参数：无。
  返 回 值：下一项随机位。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
int OnlineAdventureFlow::NextRandomBit() {
  ++randomDraws_;
  return std::uniform_int_distribution<int>(0, 1)(routeRandom_);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::TakePendingBattle
  功    能：取出待处理战斗。
  输入参数：无。
  返 回 值：战斗场次，通过 optional 表示结果是否存在。
  说    明：以 pending 为依据。
 ***************************************************************************/
std::optional<protocol::BattleId> OnlineAdventureFlow::TakePendingBattle() {
  const auto pending = pendingBattle_;
  pendingBattle_.reset();
  return pending;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::BattleSeed
  功    能：取得战斗种子。
  输入参数：battle：战斗场次。
  返 回 值：战斗种子。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
std::uint64_t OnlineAdventureFlow::BattleSeed(protocol::BattleId battle) const {
  const std::uint64_t id = static_cast<std::uint64_t>(battle);
  const auto found = battleSeeds_.find(id);
  if (found != battleSeeds_.end()) {
    return found->second;
  }
  return (seed_ ^ (id * 0x9E3779B97F4A7C15ULL)) ^ 0xA5A5A5A5C3C3C3C3ULL;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ParseAction
  功    能：计算联机冒险行为中的解析行为。
  输入参数：bytes：待处理的字节序列；requestId：关联的请求编号。
  返 回 值：联机冒险行为。
  说    明：处理过程中调用 DecodeOnlineAdventureAction。
 ***************************************************************************/
OnlineAdventureAction OnlineAdventureFlow::ParseAction(
    const std::vector<std::uint8_t>& bytes, std::uint64_t requestId) {
  OnlineAdventureAction action;
  if (DecodeOnlineAdventureAction(bytes, action)) {
    action.requestId = requestId;
  }
  return action;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::Apply
  功    能：应用。
  输入参数：player：玩家身份；action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SeatIndex、UsesPotionToken、ApplyInventoryPotion。
 ***************************************************************************/
bool OnlineAdventureFlow::Apply(PlayerId player,
                                const OnlineAdventureAction& action) {
  const int seat = SeatIndex(player);
  if (seat < 0) {
    return false;
  }
  if (UsesPotionToken(action.type) &&
      (!action.potionToken || action.potionToken != potionTokens_[seat])) {
    return false;
  }
  if (action.type == OnlineAdventureActionType::UseAdventurePotion ||
      action.type == OnlineAdventureActionType::DiscardAdventurePotion) {
    return ApplyInventoryPotion(seat, action);
  }
  if (action.type == OnlineAdventureActionType::ChoosePotionReward) {
    return phase_ == OnlineAdventurePhase::RewardPotion && action.arg2 == -1 &&
           ApplyPotionReward(seat, action.arg);
  }
  if (phase_ == OnlineAdventurePhase::Map &&
      action.type == OnlineAdventureActionType::MapVote) {
    return ApplyMapVote(seat, action.arg);
  }
  if (phase_ == OnlineAdventurePhase::RouteDraw &&
      action.type == OnlineAdventureActionType::MapVote) {
    return false;
  }
  if (phase_ == OnlineAdventurePhase::RewardCards &&
      action.type == OnlineAdventureActionType::ChooseCard) {
    return ApplyChooseCard(
        seat, action.arg2,
        action.arg < 0
            ? std::nullopt
            : std::optional<std::size_t>(static_cast<std::size_t>(action.arg)));
  }
  if ((phase_ == OnlineAdventurePhase::RewardRelic ||
       phase_ == OnlineAdventurePhase::Chest) &&
      action.type == OnlineAdventureActionType::ChooseRelic) {
    return ApplyChooseRelic(
        seat, action.arg < 0 ? std::nullopt
                             : std::optional<std::size_t>(
                                   static_cast<std::size_t>(action.arg)));
  }
  if (phase_ == OnlineAdventurePhase::Shop &&
      action.type == OnlineAdventureActionType::ShopBuyRelic) {
    return ApplyShopBuyRelic(seat, action.arg, action.arg2);
  }
  if (phase_ == OnlineAdventurePhase::RewardBossRelic &&
      action.type == OnlineAdventureActionType::ChooseBossRelic) {
    if (action.arg2 < -1) return false;
    // 保留旧版精确指定印章目标的请求，无目标的旧请求不得修改牌组。
    const auto targets =
        action.arg2 < 0
            ? std::vector<std::size_t>{}
            : std::vector<std::size_t>{static_cast<std::size_t>(action.arg2)};
    return ApplyChooseBossRelic(seat, action.arg, targets, false);
  }
  if (phase_ == OnlineAdventurePhase::RewardBossRelic &&
      action.type == OnlineAdventureActionType::ConfirmBossRelicTargets) {
    return action.arg2 == stage_ &&
           ApplyChooseBossRelic(seat, action.arg, action.targets, true);
  }
  if (phase_ == OnlineAdventurePhase::Campfire &&
      action.type == OnlineAdventureActionType::Camp) {
    const CampAction camp =
        action.arg == 0
            ? CampAction::Rest
            : (action.arg == 1 ? CampAction::Upgrade : CampAction::Remove);
    return ApplyCamp(seat, camp,
                     action.arg2 < 0
                         ? std::nullopt
                         : std::optional<std::size_t>(
                               static_cast<std::size_t>(action.arg2)));
  }
  if (phase_ == OnlineAdventurePhase::Event &&
      action.type == OnlineAdventureActionType::EventVote) {
    return ApplyEventVote(seat, action.arg, action.arg2);
  }
  if (phase_ == OnlineAdventurePhase::Event &&
      action.type == OnlineAdventureActionType::ConfirmEventTargets) {
    return action.arg2 == current_ &&
           ApplyConfirmEventTargets(seat, action.arg, action.targets);
  }
  if (phase_ == OnlineAdventurePhase::EventCards &&
      action.type == OnlineAdventureActionType::EventCard) {
    if (action.arg2 != static_cast<int>(eventGroup_) &&
        !(action.arg2 == -1 && eventGroup_ == 0))
      return false;
    return ApplyEventCard(
        seat, action.arg < 0 ? std::nullopt
                             : std::optional<std::size_t>(
                                   static_cast<std::size_t>(action.arg)));
  }
  if (phase_ == OnlineAdventurePhase::Shop &&
      action.type == OnlineAdventureActionType::ShopBuyCard) {
    return ApplyShopBuyCard(seat, action.arg);
  }
  if (phase_ == OnlineAdventurePhase::Shop &&
      action.type == OnlineAdventureActionType::ShopBuyPotion) {
    return action.arg2 == -1 && ApplyShopBuyPotion(seat, action.arg);
  }
  if (phase_ == OnlineAdventurePhase::Shop &&
      action.type == OnlineAdventureActionType::ShopRemoveCard) {
    return ApplyShopRemoveCard(seat, action.arg2);
  }
  if ((phase_ == OnlineAdventurePhase::Shop ||
       phase_ == OnlineAdventurePhase::Chest) &&
      action.type == OnlineAdventureActionType::LeaveRoom) {
    return ApplyLeaveRoom(seat);
  }
  return false;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyMapVote
  功    能：应用地图投票。
  输入参数：seat：当前席位；node：当前章节的房间编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 AvailableNodes、SetMessage、Touch。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyMapVote(int seat, int node) {
  const std::vector<int> available = AvailableNodes();
  if (std::find(available.begin(), available.end(), node) == available.end()) {
    SetMessage("这条路线当前不可进入");
    return false;
  }
  mapVotes_[seat] = node;
  if (mapVotes_[0] < 0 || mapVotes_[1] < 0) {
    message_.clear();
    Touch();
    return true;
  }
  int chosen = mapVotes_[0];
  if (mapVotes_[0] != mapVotes_[1]) {
    chosen = NextRandomBit() == 0 ? mapVotes_[0] : mapVotes_[1];
  }
  if (mapVotes_[0] != mapVotes_[1]) {
    drawChosen_ = chosen;
    phase_ = OnlineAdventurePhase::RouteDraw;
    message_.clear();
    Touch();
    return true;
  }
  return EnterChosenRoute(chosen);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::EnterChosenRoute
  功    能：进入已选路线。
  输入参数：chosen：已选条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 AvailableNodes、SetMessage、run_.Enter。
 ***************************************************************************/
bool OnlineAdventureFlow::EnterChosenRoute(int chosen) {
  const std::vector<int> available = AvailableNodes();
  if (std::find(available.begin(), available.end(), chosen) ==
      available.end()) {
    SetMessage("无法进入所选房间");
    return false;
  }
  mapVotes_[0] = -1;
  mapVotes_[1] = -1;
  drawChosen_ = -1;
  const auto room = run_.Enter(static_cast<MapNodeId>(chosen));
  if (!room) {
    SetMessage("无法进入所选房间");
    return false;
  }
  visited_.insert(chosen);
  current_ = chosen;
  message_.clear();
  RememberRoomEntry(room->type);
  EnterRoom(room->type);
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::CompleteRouteDraw
  功    能：完成路线抽牌。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 EnterChosenRoute。
 ***************************************************************************/
bool OnlineAdventureFlow::CompleteRouteDraw() {
  if (phase_ != OnlineAdventurePhase::RouteDraw || drawChosen_ < 0) {
    return false;
  }
  return EnterChosenRoute(drawChosen_);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RememberRoomEntry
  功    能：保存房间条目。
  输入参数：type：要处理的类别。
  返 回 值：无。
  说    明：处理过程中调用 run_.Checkpoint、cts::content::EncodeAdventure、point.checkpoint.assign。
 ***************************************************************************/
void OnlineAdventureFlow::RememberRoomEntry(cts::content::RoomType type) {
  roomEntry_.reset();
  const auto checkpoint = run_.Checkpoint();
  if (!checkpoint.has_value()) {
    return;
  }
  const std::string bytes = cts::content::EncodeAdventure(*checkpoint);
  if (bytes.empty()) {
    return;
  }
  OnlineAdventureSavePoint point;
  point.checkpoint.assign(bytes.begin(), bytes.end());
  point.roomType = static_cast<std::uint8_t>(type);
  point.randomDraws = randomDraws_;
  point.visited.assign(visited_.begin(), visited_.end());
  point.current = current_;
  point.stage = stage_;
  point.nextBattleId = nextBattleId_;
  switch (type) {
    case RoomType::Monster:
    case RoomType::Elite:
    case RoomType::Boss:
    case RoomType::Dragon:
      point.atRoomEntry = true;
      point.savePhase = static_cast<std::uint8_t>(OnlineAdventurePhase::Battle);
      break;
    case RoomType::Campfire:
      point.savePhase =
          static_cast<std::uint8_t>(OnlineAdventurePhase::Campfire);
      break;
    case RoomType::Event:
      point.savePhase = static_cast<std::uint8_t>(OnlineAdventurePhase::Event);
      break;
    case RoomType::Chest:
      point.savePhase = static_cast<std::uint8_t>(OnlineAdventurePhase::Chest);
      break;
    case RoomType::Shop:
      point.savePhase = static_cast<std::uint8_t>(OnlineAdventurePhase::Shop);
      break;
  }
  roomEntry_ = std::move(point);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::TakeRoomEntrySnapshot
  功    能：取出房间条目快照。
  输入参数：out：接收联机冒险存档位置的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool OnlineAdventureFlow::TakeRoomEntrySnapshot(
    OnlineAdventureSavePoint& out) const {
  if (!roomEntry_.has_value()) {
    return false;
  }
  out = *roomEntry_;
  out.nextBattleId = nextBattleId_;
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::CaptureSavePoint
  功    能：捕获存档位置。
  输入参数：out：接收联机冒险存档位置的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Resources、out.visited.assign、run_.Checkpoint。
 ***************************************************************************/
bool OnlineAdventureFlow::CaptureSavePoint(
    OnlineAdventureSavePoint& out) const {
  out = OnlineAdventureSavePoint{};
  if (!run_.Resources().Ready()) {
    return false;
  }
  out.roomType = static_cast<std::uint8_t>(roomType_);
  out.nextBattleId = nextBattleId_;
  out.randomDraws = randomDraws_;
  out.visited.assign(visited_.begin(), visited_.end());
  out.current = current_;
  out.stage = stage_;
  if (phase_ == OnlineAdventurePhase::Finished ||
      phase_ == OnlineAdventurePhase::Defeat) {
    out.completed = true;
    out.savePhase = static_cast<std::uint8_t>(phase_);
    return true;
  }
  if (phase_ == OnlineAdventurePhase::Battle) {
    std::optional<protocol::BattleId> battle;
    if (activeBattle_.has_value()) {
      battle = protocol::BattleId{static_cast<std::uint64_t>(*activeBattle_)};
    } else if (pendingBattle_.has_value()) {
      battle = *pendingBattle_;
    }
    if (!battle.has_value()) {
      return false;
    }
    const auto checkpoint = run_.Checkpoint();
    if (!checkpoint.has_value()) {
      return false;
    }
    const std::string bytes = cts::content::EncodeAdventure(*checkpoint);
    if (bytes.empty()) {
      return false;
    }
    out.checkpoint.assign(bytes.begin(), bytes.end());
    out.atRoomEntry = true;
    out.savePhase = static_cast<std::uint8_t>(OnlineAdventurePhase::Battle);
    out.battleSeed = BattleSeed(*battle);
    return true;
  }
  switch (phase_) {
    case OnlineAdventurePhase::Map:
    case OnlineAdventurePhase::RouteDraw:
    case OnlineAdventurePhase::Campfire:
    case OnlineAdventurePhase::Event:
    case OnlineAdventurePhase::Chest:
    case OnlineAdventurePhase::Shop:
      break;
    default:
      return false;
  }
  const auto checkpoint = run_.Checkpoint();
  if (!checkpoint.has_value()) {
    return false;
  }
  const std::string bytes = cts::content::EncodeAdventure(*checkpoint);
  if (bytes.empty()) {
    return false;
  }
  out.checkpoint.assign(bytes.begin(), bytes.end());
  out.atRoomEntry = false;
  out.savePhase = static_cast<std::uint8_t>(
      phase_ == OnlineAdventurePhase::RouteDraw ? OnlineAdventurePhase::Map
                                                : phase_);
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RestoreSavePoint
  功    能：恢复存档位置。
  输入参数：point：当前处理位置。
  返 回 值：无。
  说    明：处理过程中调用 routeRandom_.seed、ResetRoomState、RequestBattle。
 ***************************************************************************/
void OnlineAdventureFlow::RestoreSavePoint(
    const OnlineAdventureSavePoint& point) {
  visited_.clear();
  for (const int node : point.visited) {
    visited_.insert(node);
  }
  current_ = point.current;
  stage_ = point.stage;
  routeRandom_.seed(seed_ ^ 0x5A17C0DE12345678ULL);
  for (std::uint32_t i = 0; i < point.randomDraws; ++i) {
    (void)std::uniform_int_distribution<int>(0, 1)(routeRandom_);
  }
  randomDraws_ = point.randomDraws;
  nextBattleId_ = point.nextBattleId == 0 ? 1 : point.nextBattleId;
  battleSeeds_.clear();
  pendingBattle_.reset();
  activeBattle_.reset();
  cardNotices_ = {};
  message_.clear();
  eventId_.reset();
  eventGroup_ = 0;
  ResetRoomState();
  roomType_ = static_cast<cts::content::RoomType>(point.roomType % 8);
  phase_ = static_cast<OnlineAdventurePhase>(point.savePhase);
  roomEntry_.reset();
  if (point.atRoomEntry || phase_ == OnlineAdventurePhase::Battle) {
    phase_ = OnlineAdventurePhase::Battle;
    const std::uint64_t id = nextBattleId_;
    RequestBattle();
    battleSeeds_[id] = point.battleSeed != 0
                           ? point.battleSeed
                           : BattleSeed(protocol::BattleId{id});
  } else if (phase_ == OnlineAdventurePhase::Shop) {
    RefreshRelicChoices();
    RefreshShopView();
  } else if (phase_ == OnlineAdventurePhase::Chest) {
    RefreshRelicChoices();
  } else if (phase_ == OnlineAdventurePhase::Event) {
    if (const auto* room = run_.Rooms().Current()) {
      eventId_ = room->id;
    }
  }
  if (phase_ == OnlineAdventurePhase::Battle ||
      phase_ == OnlineAdventurePhase::Campfire ||
      phase_ == OnlineAdventurePhase::Event ||
      phase_ == OnlineAdventurePhase::Chest ||
      phase_ == OnlineAdventurePhase::Shop) {
    OnlineAdventureSavePoint entry = point;
    entry.atRoomEntry = phase_ == OnlineAdventurePhase::Battle;
    entry.battleSeed = 0;
    entry.savePhase = static_cast<std::uint8_t>(phase_);
    entry.nextBattleId = nextBattleId_;
    roomEntry_ = std::move(entry);
  }
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RestartBattle
  功    能：计算战斗场次中的重开战斗。
  输入参数：无。
  返 回 值：对应的战斗场次编号。
  说    明：处理过程中调用 run_.StartedSetup、BattleSeed、RequestBattle。
 ***************************************************************************/
protocol::BattleId OnlineAdventureFlow::RestartBattle() {
  if (phase_ != OnlineAdventurePhase::Battle || !activeBattle_) {
    return protocol::BattleId{0};
  }
  // 重连时会话可能已重启遭遇。
  const auto& setup = run_.StartedSetup();
  if (setup) {
    nextBattleId_ =
        std::max(nextBattleId_, static_cast<std::uint64_t>(setup->battle) + 1);
  }
  const std::uint64_t oldSeed =
      setup ? setup->seed
            : BattleSeed(protocol::BattleId{
                  static_cast<std::uint64_t>(*activeBattle_)});
  RequestBattle();
  battleSeeds_[static_cast<std::uint64_t>(*pendingBattle_)] = oldSeed;
  Touch();
  return *pendingBattle_;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::EnterRoom
  功    能：进入房间。
  输入参数：type：要处理的类别。
  返 回 值：无。
  说    明：处理过程中调用 ResetRoomState、RequestBattle、run_.Rooms。
 ***************************************************************************/
void OnlineAdventureFlow::EnterRoom(RoomType type) {
  roomType_ = type;
  ResetRoomState();
  switch (type) {
    case RoomType::Monster:
    case RoomType::Elite:
    case RoomType::Boss:
    case RoomType::Dragon:
      phase_ = OnlineAdventurePhase::Battle;
      RequestBattle();
      break;
    case RoomType::Campfire:
      phase_ = OnlineAdventurePhase::Campfire;
      break;
    case RoomType::Event:
      phase_ = OnlineAdventurePhase::Event;
      if (const auto* room = run_.Rooms().Current()) {
        eventId_ = room->id;
      }
      break;
    case RoomType::Chest:
      phase_ = OnlineAdventurePhase::Chest;
      RefreshRelicChoices();
      break;
    case RoomType::Shop:
      phase_ = OnlineAdventurePhase::Shop;
      RefreshRelicChoices();
      RefreshShopView();
      break;
  }
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RefreshRelicChoices
  功    能：刷新遗物选择。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 run_.OpenRelics、SeatPlayer、run_.Resources。
 ***************************************************************************/
void OnlineAdventureFlow::RefreshRelicChoices() {
  for (int i = 0; i < 2; ++i) {
    relicChoices_[i].clear();
    const auto offer = run_.OpenRelics(SeatPlayer(i));
    if (!offer) {
      continue;
    }
    const auto* assets = run_.Resources().Assets(SeatPlayer(i));
    const bool membership =
        assets && assets->relics.count(cts::content::ShopRelic(9));
    for (const auto& slot : offer->slots) {
      OnlineRelicChoiceView view;
      view.id = static_cast<std::uint64_t>(slot.id);
      view.price = slot.Price(membership);
      view.taken = slot.taken;
      relicChoices_[i].push_back(view);
    }
  }
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RefreshShopView
  功    能：刷新商店视图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 run_.Stock、SeatPlayer、run_.RemovalPrice。
 ***************************************************************************/
void OnlineAdventureFlow::RefreshShopView() {
  for (int i = 0; i < 2; ++i) {
    shopCards_[i].clear();
    shopPotions_[i].clear();
    removalPrice_[i] = 0;
    const auto stock = run_.Stock(SeatPlayer(i));
    if (stock) {
      for (const auto& slot : stock->cards) {
        OnlineShopCardView item;
        item.card.definition = static_cast<std::uint32_t>(slot.card.definition);
        item.card.upgraded = slot.card.upgraded;
        item.price = slot.price;
        item.sold = slot.sold;
        shopCards_[i].push_back(item);
      }
      for (const auto& slot : stock->potions) {
        OnlineShopPotionView item;
        item.potion = static_cast<std::uint32_t>(slot.potion);
        item.price = slot.price;
        item.sold = slot.sold;
        shopPotions_[i].push_back(item);
      }
    }
    removalPrice_[i] = run_.RemovalPrice(SeatPlayer(i)).value_or(0);
  }
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::BeginRewardCards
  功    能：开始奖励卡牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 OpenNextBattleCardGroup、Touch、AfterCardsComplete。
 ***************************************************************************/
void OnlineAdventureFlow::BeginRewardCards() {
  phase_ = OnlineAdventurePhase::RewardCards;
  mapVotes_[0] = -1;
  mapVotes_[1] = -1;
  drawChosen_ = -1;
  for (int i = 0; i < 2; ++i) OpenNextBattleCardGroup(i);
  if (rewardPending_[0] || rewardPending_[1]) {
    Touch();
    return;
  }
  AfterCardsComplete();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::OpenNextBattleCardGroup
  功    能：打开下一项战斗牌分组。
  输入参数：seat：当前席位。
  返 回 值：无。
  说    明：处理过程中调用 SeatPlayer、run_.PendingCardRewardGroup、random.uniformIndex。
 ***************************************************************************/
void OnlineAdventureFlow::OpenNextBattleCardGroup(int seat) {
  cardOffers_[seat].clear();
  rewardPending_[seat] = false;
  rewardDone_[seat] = true;
  if (!activeBattle_) return;
  const auto player = SeatPlayer(seat);
  while (const auto group = run_.PendingCardRewardGroup(player)) {
    FlowRandom random(
        seed_ ^ (static_cast<std::uint64_t>(seat + 1) * 0xD1B54A32D192ED03ULL) ^
        static_cast<std::uint64_t>(*activeBattle_) ^
        (static_cast<std::uint64_t>(*group) * 0x9E3779B97F4A7C15ULL));
    cts::content::RewardOptions options;
    const bool combat = roomType_ != RoomType::Boss &&
                        roomType_ != RoomType::Dragon &&
                        roomType_ != RoomType::Event;
    if (combat && random.uniformIndex(3) == 0)
      options.rarity = cts::content::Rarity::Uncommon;
    const auto offer =
        run_.OpenCards(*activeBattle_, player, *group, random, options);
    if (offer && !offer->choices.empty()) {
      rewardCardGroup_[seat] = static_cast<int>(*group);
      cardOffers_[seat] = ToCardRefs(offer->choices);
      rewardPending_[seat] = true;
      rewardDone_[seat] = false;
      return;
    }
    if (!run_.ChooseCard(*activeBattle_, player, *group, std::nullopt)) return;
  }
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyChooseCard
  功    能：应用选择牌。
  输入参数：seat：当前席位；group：当前处理的组号；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SetMessage、run_.ChooseCard、SeatPlayer。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyChooseCard(int seat, int group,
                                          std::optional<std::size_t> selected) {
  if (!rewardPending_[seat] || !activeBattle_.has_value()) {
    return false;
  }
  if (group == -1) group = 0;  // 未指定组号的请求只能用于主奖励。
  if (group != rewardCardGroup_[seat]) {
    SetMessage("奖励组已更改，请重新选择");
    return false;
  }
  if (selected && *selected >= cardOffers_[seat].size()) {
    SetMessage("奖励牌下标无效");
    return false;
  }
  if (!run_.ChooseCard(*activeBattle_, SeatPlayer(seat),
                       static_cast<std::size_t>(group), selected)) {
    SetMessage("领取奖励失败");
    return false;
  }
  OpenNextBattleCardGroup(seat);
  if (rewardPending_[0] || rewardPending_[1]) {
    message_.clear();
    Touch();
    return true;
  }
  message_.clear();
  AfterCardsComplete();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::AfterCardsComplete
  功    能：之后卡牌完成。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BeginPotionRewards。
 ***************************************************************************/
void OnlineAdventureFlow::AfterCardsComplete() {
  BeginPotionRewards(cts::content::PotionRewardSource::Battle);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ContinueAfterBattleRewards
  功    能：继续之后战斗奖励。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 TrySettleEvent、AfterEventSettled、run_.Rooms。
 ***************************************************************************/
void OnlineAdventureFlow::ContinueAfterBattleRewards() {
  if (roomType_ == RoomType::Event) {
    if (TrySettleEvent()) {
      AfterEventSettled();
      return;
    }
    phase_ = OnlineAdventurePhase::Event;
    if (const auto* room = run_.Rooms().Current()) {
      eventId_ = room->id;
    }
    Touch();
    return;
  }
  if (roomType_ == RoomType::Elite) {
    phase_ = OnlineAdventurePhase::RewardRelic;
    relicDone_[0] = false;
    relicDone_[1] = false;
    RefreshRelicChoices();
    Touch();
    return;
  }
  if (roomType_ == RoomType::Boss) {
    BeginBossRelics();
    return;
  }
  phase_ = OnlineAdventurePhase::Map;
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::RotatePotionToken
  功    能：轮换药水令牌。
  输入参数：seat：当前席位。
  返 回 值：无。
  说    明：由 OnlineAdventureFlow 提供，使用当前实例的状态。
 ***************************************************************************/
void OnlineAdventureFlow::RotatePotionToken(int seat) {
  potionTokens_[seat] = nextPotionToken_++;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::CanManagePotions
  功    能：判断能否管理药水。
  输入参数：seat：当前席位。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 run_.Stock、SeatPlayer、run_.Resources。
 ***************************************************************************/
bool OnlineAdventureFlow::CanManagePotions(int seat) const {
  if (phase_ != OnlineAdventurePhase::Map &&
      (phase_ != OnlineAdventurePhase::Shop || shopLeft_[seat] ||
       !run_.Stock(SeatPlayer(seat))))
    return false;
  const auto& players = run_.Resources().Players();
  return std::any_of(players.begin(), players.end(),
                     [id = SeatPlayer(seat)](const auto& player) {
                       return player.player == id && player.hp > 0;
                     });
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyInventoryPotion
  功    能：应用库存药水。
  输入参数：seat：当前席位；action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 CanManagePotions、SeatPlayer、run_.Resources。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyInventoryPotion(
    int seat, const OnlineAdventureAction& action) {
  if (!CanManagePotions(seat) || action.arg < 0 || action.arg2 <= 0)
    return false;
  const auto player = SeatPlayer(seat);
  const auto slot = static_cast<std::size_t>(action.arg);
  const auto* assets = run_.Resources().Assets(player);
  if (!assets || slot >= assets->potions.held().size() ||
      static_cast<std::uint32_t>(assets->potions.held()[slot]) !=
          static_cast<std::uint32_t>(action.arg2))
    return false;
  const bool changed =
      action.type == OnlineAdventureActionType::UseAdventurePotion
          ? run_.UsePotionOutsideBattle(player, slot)
          : run_.DiscardPotion(player, slot);
  if (!changed) return false;
  RotatePotionToken(seat);
  message_.clear();
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::BeginPotionRewards
  功    能：开始药水奖励。
  输入参数：source：操作来源。
  返 回 值：无。
  说    明：处理过程中调用 run_.RevealPotion、SeatPlayer、FinishPotionRewards。
 ***************************************************************************/
void OnlineAdventureFlow::BeginPotionRewards(
    cts::content::PotionRewardSource source) {
  potionRewardSource_ = source;
  for (int seat = 0; seat < 2; ++seat) {
    potionRewards_[seat] = run_.RevealPotion(SeatPlayer(seat), source);
  }
  if (!potionRewards_[0] && !potionRewards_[1]) {
    FinishPotionRewards(source);
    return;
  }
  for (int seat = 0; seat < 2; ++seat) RotatePotionToken(seat);
  phase_ = OnlineAdventurePhase::RewardPotion;
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::FinishPotionRewards
  功    能：结束药水奖励。
  输入参数：source：操作来源。
  返 回 值：无。
  说    明：处理过程中调用 BeginPotionRewards、ContinueAfterBattleRewards、RotatePotionToken。
 ***************************************************************************/
void OnlineAdventureFlow::FinishPotionRewards(
    cts::content::PotionRewardSource source) {
  /***************************************************************************
    类型名称：Source
    功    能：为来源定义类型别名。
    说    明：对应 cts::content::PotionRewardSource，用于联机中的来源。
   ***************************************************************************/
  using Source = cts::content::PotionRewardSource;
  switch (source) {
    case Source::Starting:
      BeginPotionRewards(Source::Map);
      return;
    case Source::Battle:
      ContinueAfterBattleRewards();
      return;
    case Source::Relic:
      if (phase_ == OnlineAdventurePhase::RewardPotion) {
        for (int seat = 0; seat < 2; ++seat) RotatePotionToken(seat);
      }
      phase_ = OnlineAdventurePhase::Shop;
      break;
    case Source::Map:
    case Source::Event:
      phase_ = OnlineAdventurePhase::Map;
      break;
  }
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyPotionReward
  功    能：应用药水奖励。
  输入参数：seat：当前席位；selection：已确认的选择结果。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SeatPlayer、run_.ResolvePotion、RotatePotionToken。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyPotionReward(int seat, int selection) {
  if (!potionRewards_[seat] || selection < -2) return false;
  const auto player = SeatPlayer(seat);
  const auto replace =
      selection < 0
          ? std::nullopt
          : std::optional<std::size_t>(static_cast<std::size_t>(selection));
  if (!run_.ResolvePotion(player, selection != -2, replace)) return false;
  RotatePotionToken(seat);
  potionRewards_[seat] = run_.RevealPotion(player, potionRewardSource_);
  message_.clear();
  if (!potionRewards_[0] && !potionRewards_[1])
    FinishPotionRewards(potionRewardSource_);
  else
    Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyChooseRelic
  功    能：应用选择遗物。
  输入参数：seat：当前席位；slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.ChooseRelic、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyChooseRelic(int seat,
                                           std::optional<std::size_t> slot) {
  if (phase_ == OnlineAdventurePhase::RewardRelic ||
      phase_ == OnlineAdventurePhase::Chest) {
    if (relicDone_[seat]) {
      return false;
    }
    if (!run_.ChooseRelic(SeatPlayer(seat), stage_,
                          static_cast<MapNodeId>(current_), slot)) {
      SetMessage("领取遗物失败");
      return false;
    }
    relicDone_[seat] = true;
    RefreshRelicChoices();
    if (relicDone_[0] && relicDone_[1]) {
      message_.clear();
      phase_ = OnlineAdventurePhase::Map;
      Touch();
      return true;
    }
    message_.clear();
    Touch();
    return true;
  }
  return false;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::BeginBossRelics
  功    能：开始首领遗物。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 run_.OpenBossRelics、SeatPlayer、AdvanceToNextStage。
 ***************************************************************************/
void OnlineAdventureFlow::BeginBossRelics() {
  phase_ = OnlineAdventurePhase::RewardBossRelic;
  bossDone_[0] = false;
  bossDone_[1] = false;
  for (int i = 0; i < 2; ++i) {
    bossChoices_[i].clear();
    const auto offer = run_.OpenBossRelics(SeatPlayer(i));
    if (!offer) {
      bossDone_[i] = true;
      continue;
    }
    bossChoiceStage_ = offer->boss;
    for (const auto id : offer->relics) {
      OnlineRelicChoiceView choice;
      choice.id = static_cast<std::uint64_t>(id);
      bossChoices_[i].push_back(choice);
    }
  }
  if (bossDone_[0] && bossDone_[1]) {
    AdvanceToNextStage();
    return;
  }
  Touch();
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyChooseBossRelic
  功    能：应用选择首领遗物。
  输入参数：seat：当前席位；index：目标索引；targets：按选择顺序提供的目标集合；
            explicitTargets：是否指定的目标集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StrictlyIncreasing、SeatPlayer、run_.Resources。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyChooseBossRelic(
    int seat, int index, const std::vector<std::size_t>& targets,
    bool explicitTargets) {
  if (bossDone_[seat] || index < 0 ||
      static_cast<std::size_t>(index) >= bossChoices_[seat].size()) {
    return false;
  }
  const RelicDefinitionId id{static_cast<std::uint32_t>(
      bossChoices_[seat][static_cast<std::size_t>(index)].id)};
  const std::size_t count = id == kBossAstrolabe ? 3
                            : id == kBossCage    ? 2
                            : id == kBossStamp   ? 1
                                                 : 0;
  if (targets.size() != count || !StrictlyIncreasing(targets) ||
      (count == 0 && explicitTargets) || (count > 1 && !explicitTargets))
    return false;
  const auto playerId = SeatPlayer(seat);
  const auto& players = run_.Resources().Players();
  const auto player =
      std::find_if(players.begin(), players.end(),
                   [playerId](const auto& p) { return p.player == playerId; });
  if (player == players.end()) return false;

  // 星盘替换指定位置，潘多拉只替换原始基础牌，均不移动牌位。空笼不产生卡牌回执，提交时追加铃铛诅咒和印章副本。
  std::vector<std::pair<std::size_t, OnlineCardRef>> transformed;
  if (id == kBossAstrolabe) {
    for (const auto slot : targets) {
      if (slot >= player->deck.size()) return false;
      transformed.emplace_back(slot, ToCardRef(player->deck[slot]));
    }
  } else if (id == kBossPandora) {
    for (std::size_t slot = 0; slot < player->deck.size(); ++slot) {
      const auto& card = player->deck[slot];
      if (card.definition == cts::content::CardId(player->character, 1) ||
          card.definition == cts::content::CardId(player->character, 2)) {
        transformed.emplace_back(slot, ToCardRef(card));
      }
    }
  }
  const auto oldSize = player->deck.size();
  if (!run_.ChooseBossRelic(playerId, bossChoiceStage_, id, targets))
    return false;

  auto& notices = cardNotices_[seat];
  for (const auto& [slot, previous] : transformed)
    notices.push_back({ToCardRef(player->deck[slot]), previous,
                       OnlineCardNoticeSource::BossRelic});
  for (auto slot = oldSize; slot < player->deck.size(); ++slot)
    notices.push_back({ToCardRef(player->deck[slot]), std::nullopt,
                       OnlineCardNoticeSource::BossRelic});
  bossDone_[seat] = true;
  message_.clear();
  if (bossDone_[0] && bossDone_[1]) {
    AdvanceToNextStage();
    return true;
  }
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::AdvanceToNextStage
  功    能：推进转为下一项章节。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 cts::content::GenerateStageMap、run_.AdvanceStage、SetMessage。
 ***************************************************************************/
void OnlineAdventureFlow::AdvanceToNextStage() {
  const int nextStage = stage_ + 1;
  const auto map = cts::content::GenerateStageMap(nextStage, seed_);
  if (!map || !run_.AdvanceStage(std::move(*map))) {
    SetMessage("进入下一阶段失败");
    return;
  }
  stage_ = nextStage;
  current_ = -1;
  visited_.clear();
  roomType_ = RoomType::Monster;
  ResetRoomState();
  message_.clear();
  BeginPotionRewards(cts::content::PotionRewardSource::Map);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyCamp
  功    能：应用火堆。
  输入参数：seat：当前席位；action：选择的火堆操作；target：目标条目的下标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Camp、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyCamp(int seat, CampAction action,
                                    std::optional<std::size_t> target) {
  if (campDone_[seat]) {
    return false;
  }
  if (!run_.Camp(SeatPlayer(seat), action, target)) {
    SetMessage("火堆行动失败");
    return false;
  }
  campDone_[seat] = true;
  message_.clear();
  if (campDone_[0] && campDone_[1]) {
    phase_ = OnlineAdventurePhase::Map;
  }
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyEventVote
  功    能：应用事件投票。
  输入参数：seat：当前席位；option：选项下标；target：效果作用的目标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Rooms、ApplyEventTrade、run_.Resources。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyEventVote(int seat, int option, int target) {
  const auto* current = run_.Rooms().Current();
  if (!current) {
    return false;
  }
  if (current->id == EventId::T27) {
    return ApplyEventTrade(seat, option, target);
  }
  // 共同投票保持锁定，尚未确认的个人卖方仍可取消交易。
  const auto& players = run_.Resources().Players();
  if (HasEventDeckPrompt(*current, players)) {
    const auto* info = cts::content::FindEvent(current->id);
    const auto voter = std::find_if(
        players.begin(), players.end(),
        [id = SeatPlayer(seat)](const auto& p) { return p.player == id; });
    if (!info || info->decision != cts::content::EventDecision::Individual ||
        option != 1 || eventTargetSelections_[seat] || voter == players.end() ||
        EventDeckPromptFor(*current, *voter, players.size() == 2).option != 0)
      return false;
  }
  if (target != (IsArenaRematch(*current) ? kArenaRematchGroup : -1)) {
    return false;
  }
  if (option < 0 ||
      !run_.Vote(SeatPlayer(seat), static_cast<std::size_t>(option))) {
    SetMessage("这个选项当前不可选择");
    return false;
  }
  message_.clear();
  const auto* room = run_.Rooms().Current();
  if (!room) {
    return false;
  }
  if ((room->phase == cts::content::EventPhase::Choosing ||
       room->phase == cts::content::EventPhase::Rematch) &&
      room->votes.find(SeatPlayer(0)) != room->votes.end() &&
      room->votes.find(SeatPlayer(1)) != room->votes.end() &&
      room->votes.at(SeatPlayer(0)) != room->votes.at(SeatPlayer(1)) &&
      cts::content::FindEvent(room->id) != nullptr &&
      cts::content::FindEvent(room->id)->decision !=
          cts::content::EventDecision::Vote) {
    const bool firstWins = NextRandomBit() == 0;
    const cts::battle::PlayerId winner =
        firstWins ? SeatPlayer(0) : SeatPlayer(1);
    const cts::battle::PlayerId loser =
        firstWins ? SeatPlayer(1) : SeatPlayer(0);
    run_.Vote(loser, static_cast<std::size_t>(room->votes.at(winner)));
    room = run_.Rooms().Current();
    if (!room) {
      return false;
    }
  }
  if (room->phase == cts::content::EventPhase::Choosing ||
      room->phase == cts::content::EventPhase::Rematch) {
    Touch();
    return true;
  }
  if (room->phase == cts::content::EventPhase::Chosen ||
      room->phase == cts::content::EventPhase::Reward) {
    if (TrySettleEvent()) {
      AfterEventSettled();
      return true;
    }
    if (HasEventDeckPrompt(*room, players)) {
      Touch();
      return true;
    }
    if (room->phase == cts::content::EventPhase::Chosen && room->choice &&
        *room->choice == 0) {
      phase_ = OnlineAdventurePhase::Battle;
      roomType_ = RoomType::Event;
      RequestBattle();
      Touch();
      return true;
    }
    Touch();
    return true;
  }
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::EventTradeCandidates
  功    能：取得事件交易候选。
  输入参数：seat：当前席位。
  返 回 值：遗物定义编号列表。
  说    明：处理过程中调用 SeatPlayer、run_.Resources、resources.Assets。
 ***************************************************************************/
std::vector<RelicDefinitionId> OnlineAdventureFlow::EventTradeCandidates(
    int seat) const {
  const auto player = SeatPlayer(seat);
  const auto& resources = run_.Resources();
  const auto* assets = resources.Assets(player);
  std::vector<RelicDefinitionId> candidates;
  if (assets && run_.Rooms().CanChoose(player, 0, resources.Players())) {
    for (const auto id : assets->relics) {
      if (cts::content::CanTradeInRelic(id)) {
        candidates.push_back(id);
      }
    }
  }
  return candidates;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyEventTrade
  功    能：应用事件交易。
  输入参数：seat：当前席位；option：选项下标；target：效果作用的目标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 validSelection、SetMessage、Touch。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyEventTrade(int seat, int option, int target) {
  if (eventTradeSelections_[seat]) {
    return false;
  }
  const auto validSelection = [this](int index, int selection) {
    if (selection == -1) {
      return run_.Rooms().CanChoose(SeatPlayer(index), 1,
                                    run_.Resources().Players());
    }
    const auto candidates = EventTradeCandidates(index);
    const RelicDefinitionId id{static_cast<std::uint32_t>(selection)};
    return std::find(candidates.begin(), candidates.end(), id) !=
           candidates.end();
  };
  if (!((option == 0 && target > 0) || (option == 1 && target == -1)) ||
      !validSelection(seat, target)) {
    SetMessage("置换选择无效，请重选自己的遗物或离开");
    return false;
  }

  eventTradeSelections_[seat] = target;
  const int other = 1 - seat;
  if (!eventTradeSelections_[other]) {
    message_.clear();
    Touch();
    return true;
  }
  if (!validSelection(other, *eventTradeSelections_[other])) {
    eventTradeSelections_[other].reset();
    SetMessage("先前确认的置换已失效，请重新选择或离开");
    return true;
  }

  // 双方确认后只将交出的编号传给核心，两人的交易和奖励一并提交或取消。
  EventRelicTargets tradeIns;
  for (int i = 0; i < 2; ++i) {
    const auto player = SeatPlayer(i);
    const int selection = *eventTradeSelections_[i];
    if (selection > 0) {
      tradeIns.emplace(
          player, RelicDefinitionId{static_cast<std::uint32_t>(selection)});
    }
  }
  if (!run_.Vote(SeatPlayer(0), tradeIns.count(SeatPlayer(0)) ? 0 : 1) ||
      !run_.Vote(SeatPlayer(1), tradeIns.count(SeatPlayer(1)) ? 0 : 1) ||
      !run_.SettleEvent({}, tradeIns)) {
    // 结算失败不会消耗资源，重试时可以覆盖核心投票。
    eventTradeSelections_[0].reset();
    eventTradeSelections_[1].reset();
    SetMessage("置换未成交，未扣除遗物；双方请重新选择或离开");
    return false;
  }

  message_.clear();
  AfterEventSettled();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyConfirmEventTargets
  功    能：应用确认事件目标集合。
  输入参数：seat：当前席位；option：选项下标；targets：按选择顺序提供的目标集合。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Rooms、run_.Resources、SeatPlayer。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyConfirmEventTargets(
    int seat, int option, const std::vector<std::size_t>& targets) {
  const auto* room = run_.Rooms().Current();
  const auto& players = run_.Resources().Players();
  const auto id = SeatPlayer(seat);
  const auto player =
      std::find_if(players.begin(), players.end(),
                   [id](const auto& p) { return p.player == id; });
  if (!room || player == players.end() || option < 0 ||
      eventTargetSelections_[seat])
    return false;
  const auto prompt = EventDeckPromptFor(*room, *player, players.size() == 2);
  if (prompt.option != option ||
      targets.size() < static_cast<std::size_t>(prompt.rule.minCount) ||
      targets.size() > static_cast<std::size_t>(prompt.rule.maxCount) ||
      !StrictlyIncreasing(targets))
    return false;
  const auto legal = cts::content::LegalEventDeckTargets(
      room->id, static_cast<std::size_t>(option), room->victoryRound, *player,
      players.size() == 2);
  if (!std::includes(legal.begin(), legal.end(), targets.begin(),
                     targets.end()))
    return false;

  eventTargetSelections_[seat] = targets;
  message_.clear();
  for (const auto& participant : players) {
    const int other = SeatIndex(participant.player);
    if (other >= 0 && !eventTargetSelections_[other] &&
        EventDeckPromptFor(*room, participant, players.size() == 2).option >=
            0) {
      Touch();
      return true;
    }
  }
  if (TrySettleEvent()) {
    AfterEventSettled();
    return true;
  }
  // 结算整体失败时重新显示双方选择界面，不扣资源。
  for (auto& selection : eventTargetSelections_) selection.reset();
  SetMessage("事件结算失败，未修改牌组；请重新选择目标");
  return false;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::TrySettleEvent
  功    能：尝试结算事件。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Rooms、IsArenaRematch、run_.SettleEvent。
 ***************************************************************************/
bool OnlineAdventureFlow::TrySettleEvent() {
  const auto* room = run_.Rooms().Current();
  if (!room || room->id == EventId::T27) {
    return false;
  }
  if (room->id == EventId::T23) {
    // 竞技场无需指定牌组目标，两种奖励都只能由权威端发放。
    if (IsArenaRematch(*room) ||
        (room->phase == EventPhase::Chosen && room->choice == 0)) {
      return false;
    }
    return run_.SettleEvent();
  }
  const auto& players = run_.Resources().Players();
  std::vector<DeckEntry> before[2];
  for (int i = 0; i < 2; ++i)
    if (static_cast<std::size_t>(i) < players.size())
      before[i] = players[i].deck;
  const auto settle = [&](const EventTargets& targets) {
    if (!run_.SettleEvent(targets, {})) return false;
    const auto* receipt =
        run_.Rooms().Receipt(static_cast<MapNodeId>(current_));
    const auto& committed = run_.Resources().Players();
    if (!receipt || receipt->changes.size() != 2 || committed.size() != 2)
      return true;
    for (int i = 0; i < 2; ++i) {
      const int seat = SeatIndex(committed[i].player);
      if (seat < 0) continue;
      const auto& after = committed[i].deck;
      auto& notices = cardNotices_[seat];
      const auto& change = receipt->changes[i];
      const bool transformed =
          (receipt->id == EventId::T02 && change.option == 1) ||
          (receipt->id == EventId::Z05 && change.option == 1) ||
          ((receipt->id == EventId::T10 || receipt->id == EventId::D08) &&
           change.option == 0);
      if (const auto it = targets.find(committed[i].player);
          transformed && it != targets.end()) {
        for (auto index : it->second)
          if (index < before[i].size() && index < after.size() &&
              (before[i][index].definition != after[index].definition ||
               before[i][index].upgraded != after[index].upgraded))
            notices.push_back(
                {ToCardRef(after[index]), ToCardRef(before[i][index])});
      }
      for (std::size_t index = before[i].size(); index < after.size(); ++index)
        notices.push_back({ToCardRef(after[index]), std::nullopt});
    }
    return true;
  };
  EventTargets targets;
  for (const auto& player : players) {
    const auto prompt = EventDeckPromptFor(*room, player, players.size() == 2);
    if (prompt.option < 0) continue;
    const int seat = SeatIndex(player.player);
    if (seat < 0 || !eventTargetSelections_[seat]) return false;
    targets.emplace(player.player, *eventTargetSelections_[seat]);
  }
  return settle(targets);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::AfterEventSettled
  功    能：之后事件已结算。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 run_.Rooms、Touch、LoadEventGroup。
 ***************************************************************************/
void OnlineAdventureFlow::AfterEventSettled() {
  const auto* room = run_.Rooms().Current();
  if (room && room->phase == EventPhase::Defeat) {
    phase_ = OnlineAdventurePhase::Defeat;
    message_.clear();
    Touch();
    return;
  }
  if (room) {
    eventId_ = room->id;
  }
  LoadEventGroup(0);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::LoadEventGroup
  功    能：读取事件分组。
  输入参数：fromGroup：来源组号。
  返 回 值：无。
  说    明：处理过程中调用 Touch、run_.Resources、SeatPlayer。
 ***************************************************************************/
void OnlineAdventureFlow::LoadEventGroup(std::size_t fromGroup) {
  if (!eventId_.has_value()) {
    phase_ = OnlineAdventurePhase::Map;
    Touch();
    return;
  }
  for (std::size_t group = fromGroup; group < 8; ++group) {
    bool any = false;
    for (int i = 0; i < 2; ++i) {
      const auto* offer =
          run_.Resources().EventOffer(*eventId_, SeatPlayer(i), group);
      if (offer && !offer->empty()) {
        any = true;
        break;
      }
    }
    if (!any) {
      continue;
    }
    eventGroup_ = group;
    phase_ = OnlineAdventurePhase::EventCards;
    for (int i = 0; i < 2; ++i) {
      eventCards_[i].clear();
      eventHasOffer_[i] = false;
      eventCardDone_[i] = false;
      const auto* offer =
          run_.Resources().EventOffer(*eventId_, SeatPlayer(i), group);
      if (offer && !offer->empty()) {
        eventCards_[i] = ToCardRefs(*offer);
        eventHasOffer_[i] = true;
      }
    }
    Touch();
    return;
  }
  BeginPotionRewards(cts::content::PotionRewardSource::Event);
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyEventCard
  功    能：应用事件牌。
  输入参数：seat：当前席位；selected：已选中的条目。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.ChooseEventCard、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyEventCard(int seat,
                                         std::optional<std::size_t> selected) {
  if (!eventId_.has_value() || !eventHasOffer_[seat] || eventCardDone_[seat]) {
    return false;
  }
  if (selected && *selected >= eventCards_[seat].size()) {
    return false;
  }
  if (!run_.ChooseEventCard(*eventId_, SeatPlayer(seat), eventGroup_,
                            selected)) {
    SetMessage("选择事件卡牌失败");
    return false;
  }
  eventCardDone_[seat] = true;
  eventCards_[seat].clear();
  eventHasOffer_[seat] = false;
  if ((eventHasOffer_[0] && !eventCardDone_[0]) ||
      (eventHasOffer_[1] && !eventCardDone_[1])) {
    message_.clear();
    Touch();
    return true;
  }
  message_.clear();
  LoadEventGroup(eventGroup_ + 1);
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyShopBuyRelic
  功    能：应用商店购买遗物。
  输入参数：seat：当前席位；slot：目标槽位的索引；copyTarget：复制操作选择的目标牌下标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 SeatPlayer、run_.Resources、CanCopyShopDeckPosition。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyShopBuyRelic(int seat, int slot,
                                            int copyTarget) {
  if (shopLeft_[seat] || slot < -1 || copyTarget < -1 ||
      (slot == -1 && copyTarget != -1)) {
    return false;
  }
  const auto playerId = SeatPlayer(seat);
  const auto& players = run_.Resources().Players();
  const auto player =
      std::find_if(players.begin(), players.end(),
                   [playerId](const auto& p) { return p.player == playerId; });
  if (player == players.end()) return false;
  std::optional<std::size_t> target;
  if (copyTarget >= 0) {
    const auto index = static_cast<std::size_t>(copyTarget);
    if (!CanCopyShopDeckPosition(*player, index)) return false;
    target = index;
  }
  const auto oldSize = player->deck.size();
  const auto offerSlot =
      slot == -1 ? std::nullopt
                 : std::optional<std::size_t>(static_cast<std::size_t>(slot));
  if (!run_.ChooseRelic(playerId, stage_, static_cast<MapNodeId>(current_),
                        offerSlot, target)) {
    return false;
  }
  // 多莉之镜复制选定牌位，获取类遗物可能升级副本。
  for (auto index = oldSize; index < player->deck.size(); ++index)
    cardNotices_[seat].push_back({ToCardRef(player->deck[index]), std::nullopt,
                                  OnlineCardNoticeSource::ShopRelic});
  RefreshRelicChoices();
  RefreshShopView();
  message_.clear();
  if (slot >= 0) RotatePotionToken(seat);  // 部分遗物会改变容量或选择资格。
  BeginPotionRewards(cts::content::PotionRewardSource::Relic);
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyShopBuyCard
  功    能：应用商店购买牌。
  输入参数：seat：当前席位；slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.BuyCard、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyShopBuyCard(int seat, int slot) {
  if (shopLeft_[seat] || slot < 0) {
    return false;
  }
  if (!run_.BuyCard(SeatPlayer(seat), stage_, static_cast<MapNodeId>(current_),
                    static_cast<std::size_t>(slot))) {
    SetMessage("购买卡牌失败");
    return false;
  }
  RefreshShopView();
  message_.clear();
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyShopBuyPotion
  功    能：应用商店购买药水。
  输入参数：seat：当前席位；slot：目标槽位的索引。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.BuyPotion、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyShopBuyPotion(int seat, int slot) {
  if (shopLeft_[seat] || slot < 0) {
    return false;
  }
  if (!run_.BuyPotion(SeatPlayer(seat), stage_,
                      static_cast<MapNodeId>(current_),
                      static_cast<std::size_t>(slot))) {
    SetMessage("购买药水失败");
    return false;
  }
  RotatePotionToken(seat);
  RefreshShopView();
  message_.clear();
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyShopRemoveCard
  功    能：应用商店移除牌。
  输入参数：seat：当前席位；deckIndex：永久牌组中的下标。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.RemoveAtShop、SeatPlayer、SetMessage。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyShopRemoveCard(int seat, int deckIndex) {
  if (shopLeft_[seat] || deckIndex < 0) {
    return false;
  }
  if (!run_.RemoveAtShop(SeatPlayer(seat), stage_,
                         static_cast<MapNodeId>(current_),
                         static_cast<std::size_t>(deckIndex))) {
    SetMessage("删除卡牌失败");
    return false;
  }
  RefreshShopView();
  message_.clear();
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ApplyLeaveRoom
  功    能：应用离开房间。
  输入参数：seat：当前席位。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.ChooseRelic、SeatPlayer、Touch。
 ***************************************************************************/
bool OnlineAdventureFlow::ApplyLeaveRoom(int seat) {
  if (phase_ == OnlineAdventurePhase::Chest) {
    if (relicDone_[seat]) {
      return false;
    }
    if (!run_.ChooseRelic(SeatPlayer(seat), stage_,
                          static_cast<MapNodeId>(current_), std::nullopt)) {
      return false;
    }
    relicDone_[seat] = true;
    if (relicDone_[0] && relicDone_[1]) {
      phase_ = OnlineAdventurePhase::Map;
    }
    message_.clear();
    Touch();
    return true;
  }
  if (phase_ != OnlineAdventurePhase::Shop || shopLeft_[seat]) {
    return false;
  }
  const auto offer = run_.OpenRelics(SeatPlayer(seat));
  if (offer && !offer->closed) {
    run_.ChooseRelic(SeatPlayer(seat), stage_, static_cast<MapNodeId>(current_),
                     std::nullopt);
  }
  shopLeft_[seat] = true;
  RotatePotionToken(seat);
  if (shopLeft_[0] && shopLeft_[1]) {
    phase_ = OnlineAdventurePhase::Map;
  }
  message_.clear();
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::OnBattleFinished
  功    能：处理战斗完成时的回调。
  输入参数：settlement：本次战斗的结算信息。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 run_.Snapshot、Touch、run_.Rooms。
 ***************************************************************************/
bool OnlineAdventureFlow::OnBattleFinished(
    std::optional<cts::content::BattleSettlement> settlement) {
  if (phase_ != OnlineAdventurePhase::Battle || !activeBattle_ || !settlement) {
    return false;
  }
  // 重连可独立重启遭遇并更新编号，后续战斗和奖励必须避开旧序号。
  const auto terminal = run_.Snapshot();
  const auto finished = static_cast<std::uint64_t>(terminal.stamp.battle);
  if (terminal.outcome != settlement->outcome ||
      finished < static_cast<std::uint64_t>(*activeBattle_)) {
    return false;
  }
  activeBattle_ = terminal.stamp.battle;
  nextBattleId_ = std::max(nextBattleId_, finished + 1);
  if (settlement->outcome == cts::battle::BattleOutcome::Defeat) {
    phase_ = OnlineAdventurePhase::Defeat;
    message_.clear();
    Touch();
    return true;
  }
  if (roomType_ == RoomType::Dragon) {
    phase_ = OnlineAdventurePhase::Finished;
    message_.clear();
    Touch();
    return true;
  }
  const auto* room =
      roomType_ == RoomType::Event ? run_.Rooms().Current() : nullptr;
  if (room && room->id == EventId::T23) {
    // 两场指定遭遇均无普通战利品。首胜后再次投票，第二次获胜才结算对应奖励。
    activeBattle_.reset();
    AfterCardsComplete();
    return true;
  }
  BeginRewardCards();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::OnBattleStartFailed
  功    能：处理战斗开始失败时的回调。
  输入参数：无。
  返 回 值：true。
  说    明：处理过程中调用 Touch。
 ***************************************************************************/
bool OnlineAdventureFlow::OnBattleStartFailed() {
  pendingBattle_.reset();
  message_ = "开始战斗失败";
  phase_ = OnlineAdventurePhase::Map;
  Touch();
  return true;
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::ObserveBattleFrame
  功    能：观察战斗状态帧。
  输入参数：stamp：观察到的战斗标记。
  返 回 值：无。
  说    明：处理过程中调用 Touch。
 ***************************************************************************/
void OnlineAdventureFlow::ObserveBattleFrame(
    std::optional<cts::battle::BattleViewStamp> stamp) {
  if (phase_ != OnlineAdventurePhase::Battle) {
    battleFrame_.reset();
    return;
  }
  if (stamp.has_value() != battleFrame_.has_value() ||
      (stamp && (stamp->battle != battleFrame_->battle ||
                 stamp->version != battleFrame_->version))) {
    // 实时复盘可独立更新。只标记新帧或战斗取消，忽略重复轮询和重复帧。
    battleFrame_ = stamp;
    Touch();
  }
}

/***************************************************************************
  函数名称：OnlineAdventureFlow::View
  功    能：构建当前联机冒险的公开视图。
  输入参数：无。
  返 回 值：包含修订号、阶段、地图和玩家信息的视图。
  说    明：从当前冒险进度生成供界面和网络使用的副本。
 ***************************************************************************/
OnlineAdventureView OnlineAdventureFlow::View() const {
  OnlineAdventureView view;
  view.revision = revision_;
  view.phase = phase_;
  const auto& map = run_.Rooms().Rooms().Map();
  view.stage = map.stage;
  view.finalMap = map.stage >= 4;
  view.current =
      phase_ == OnlineAdventurePhase::RouteDraw ? drawChosen_ : current_;
  view.drawChosen = drawChosen_;
  view.won = phase_ == OnlineAdventurePhase::Finished;
  view.defeated = phase_ == OnlineAdventurePhase::Defeat;
  view.message = message_;
  const int displayNode =
      phase_ == OnlineAdventurePhase::RouteDraw ? current_ : view.current;
  if (displayNode >= 0 &&
      static_cast<std::size_t>(displayNode) < map.nodes.size()) {
    view.floor = map.nodes[static_cast<std::size_t>(displayNode)].floor;
  }
  for (std::size_t i = 0; i < map.nodes.size(); ++i) {
    OnlineMapNodeView node;
    node.id = static_cast<int>(i);
    node.floor = map.nodes[i].floor;
    node.column = map.nodes[i].column;
    node.type = map.nodes[i].type;
    node.visited = visited_.count(static_cast<int>(i)) != 0;
    for (const MapNodeId next : map.nodes[i].next) {
      node.next.push_back(static_cast<int>(next));
    }
    view.nodes.push_back(node);
  }
  if (phase_ == OnlineAdventurePhase::Map) {
    view.available = AvailableNodes();
  }
  const auto& players = run_.Resources().Players();
  const cts::content::EventRoom* eventRoom = run_.Rooms().Current();
  view.eventTrade = phase_ == OnlineAdventurePhase::Event && eventRoom &&
                    eventRoom->id == EventId::T27;
  // 网络视图统一按房主、访客排列。流程数组和投票按协议席位索引，不依赖资源顺序。
  for (int i = 0; i < 2; ++i) {
    const auto id = SeatPlayer(i);
    const auto it =
        std::find_if(players.begin(), players.end(),
                     [id](const auto& player) { return player.player == id; });
    if (it == players.end()) {
      continue;
    }
    const auto& player = *it;
    OnlinePlayerAdventureView pv;
    pv.cardNotices = cardNotices_[i];
    pv.player = static_cast<std::uint64_t>(player.player);
    pv.hp = player.hp;
    pv.maxHp = player.maxHp;
    pv.gold = player.gold;
    pv.deckSize = static_cast<int>(player.deck.size());
    pv.deckCards = ToCardRefs(player.deck);
    pv.character = static_cast<std::uint32_t>(player.character);
    if (phase_ == OnlineAdventurePhase::Map ||
        phase_ == OnlineAdventurePhase::RouteDraw) {
      pv.vote = mapVotes_[i];
    } else if (view.eventTrade) {
      pv.done = eventTradeSelections_[i].has_value();
      if (pv.done) {
        pv.vote = *eventTradeSelections_[i] == -1 ? 1 : 0;
      }
      pv.eventTradeCandidates = EventTradeCandidates(i);
    } else if (eventRoom && (phase_ == OnlineAdventurePhase::Event ||
                             phase_ == OnlineAdventurePhase::EventCards)) {
      const auto vote = eventRoom->votes.find(SeatPlayer(i));
      if (vote != eventRoom->votes.end()) {
        pv.vote = static_cast<int>(vote->second);
      }
      if (phase_ == OnlineAdventurePhase::Event) {
        const auto prompt =
            EventDeckPromptFor(*eventRoom, player, players.size() == 2);
        if (prompt.option >= 0) {
          pv.eventTargetOption = prompt.option;
          pv.eventTargetMin = static_cast<std::size_t>(prompt.rule.minCount);
          pv.eventTargetMax = static_cast<std::size_t>(prompt.rule.maxCount);
          pv.eventTargetSlots = cts::content::LegalEventDeckTargets(
              eventRoom->id, static_cast<std::size_t>(prompt.option),
              eventRoom->victoryRound, player, players.size() == 2);
          pv.done = eventTargetSelections_[i].has_value();
        }
      }
    }
    if (const auto* assets = run_.Resources().Assets(SeatPlayer(i))) {
      for (const auto relic : assets->acquisitionOrder) {
        pv.relics.push_back(static_cast<std::uint64_t>(relic));
      }
      for (const auto potion : assets->potions.held()) {
        pv.potions.push_back(static_cast<std::uint32_t>(potion));
      }
      pv.potionCapacity = static_cast<int>(assets->potions.capacity());
      pv.canGainPotion = player.canGainPotion && assets->potions.canGainPotion;
      if (CanManagePotions(i)) pv.potionToken = potionTokens_[i];
    }
    switch (phase_) {
      case OnlineAdventurePhase::RewardCards:
        pv.cards = cardOffers_[i];
        pv.rewardCardGroup = rewardCardGroup_[i];
        pv.done = rewardDone_[i];
        break;
      case OnlineAdventurePhase::RewardPotion:
        pv.done = !potionRewards_[i];
        if (potionRewards_[i]) {
          pv.potionReward = static_cast<std::uint32_t>(*potionRewards_[i]);
          pv.potionRewardSource = potionRewardSource_;
          pv.potionToken = potionTokens_[i];
        }
        break;
      case OnlineAdventurePhase::RewardRelic:
      case OnlineAdventurePhase::Chest:
        pv.relicChoices = relicChoices_[i];
        pv.done = relicDone_[i];
        break;
      case OnlineAdventurePhase::RewardBossRelic:
        pv.relicChoices = bossChoices_[i];
        pv.done = bossDone_[i];
        if (!pv.done) {
          const auto* offer = run_.Resources()
                                  .Assets(player.player)
                                  ->bosses.Issued(bossChoiceStage_);
          if (offer && player.canAddCard && player.deck.size() < 4096)
            pv.bossStampTargets = offer->ValidStampSlots(player.deck);
          if (offer && std::any_of(offer->relics.begin(), offer->relics.end(),
                                   [](auto id) {
                                     return id == kBossAstrolabe ||
                                            id == kBossCage;
                                   })) {
            for (std::size_t index = 0; index < player.deck.size(); ++index)
              if (BossEditable(player.deck[index]))
                pv.bossEditableTargets.push_back(index);
          }
        }
        break;
      case OnlineAdventurePhase::Campfire:
        pv.done = campDone_[i];
        break;
      case OnlineAdventurePhase::EventCards:
        pv.cards = eventCards_[i];
        pv.done = eventCardDone_[i] || !eventHasOffer_[i];
        break;
      case OnlineAdventurePhase::Shop: {
        pv.relicChoices = relicChoices_[i];
        pv.shopCards = shopCards_[i];
        pv.shopPotions = shopPotions_[i];
        pv.removalPrice = removalPrice_[i];
        pv.done = shopLeft_[i];
        const auto* assets = run_.Resources().Assets(player.player);
        if (!pv.done && assets) {
          const auto offer = assets->relicOffers.find(
              {stage_, static_cast<MapNodeId>(current_)});
          if (offer != assets->relicOffers.end() && !offer->second.closed &&
              std::any_of(pv.relicChoices.begin(), pv.relicChoices.end(),
                          [&player](const auto& slot) {
                            return slot.id == static_cast<std::uint64_t>(
                                                  cts::content::ShopRelic(4)) &&
                                   !slot.taken && player.gold >= slot.price;
                          })) {
            for (std::size_t index = 0; index < player.deck.size(); ++index) {
              if (CanCopyShopDeckPosition(player, index)) {
                pv.shopRelicCopyTargets.push_back(static_cast<int>(index));
              }
            }
          }
        }
        break;
      }
      default:
        break;
    }
    view.players.push_back(std::move(pv));
  }
  view.statistics = ProjectStatistics(run_, view.players);
  if ((phase_ == OnlineAdventurePhase::Event ||
       phase_ == OnlineAdventurePhase::EventCards) &&
      eventRoom) {
    const bool rematch = IsArenaRematch(*eventRoom);
    if (const auto* info = cts::content::FindEvent(eventRoom->id)) {
      view.eventName = std::string(info->name);
      view.eventDecision = static_cast<int>(info->decision);
      if (rematch) {
        for (const auto text : cts::content::ArenaOptions(true)) {
          view.eventOptions.emplace_back(text);
        }
      } else {
        for (const auto text : info->options) {
          view.eventOptions.emplace_back(text);
        }
      }
    }
    if (!rematch && eventRoom->choice) {
      view.eventChoice = static_cast<int>(*eventRoom->choice);
    }
    view.eventGroup =
        rematch ? kArenaRematchGroup : static_cast<int>(eventGroup_);
  }
  return view;
}

}  // namespace cts::network
