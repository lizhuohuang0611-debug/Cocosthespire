/***************************************************************************
  文件名称：ProtocolCodecTests.cpp
  功    能：验证协议编解码相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BinaryReader、BinaryWriter、Codec 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"
#include "Protocol/Codec.h"
#include "TestSupport.h"

namespace cts::test {

namespace {

using namespace cts::protocol;

/***************************************************************************
  函数名称：MakeSnapshot
  功    能：计算战斗快照中的构造快照。
  输入参数：无。
  返 回 值：当前发布状态的快照副本。
  说    明：供协议编解码相关用例使用。
 ***************************************************************************/
BattleSnapshot MakeSnapshot() {
  BattleSnapshot snapshot;
  snapshot.stamp.battle = BattleId{7};
  snapshot.stamp.round = 3;
  snapshot.stamp.version = 12;
  snapshot.phase = BattlePhase::PlayerAction;

  PlayerView host;
  host.player = kHostPlayer;
  host.combatant.id = EntityId{100};
  host.combatant.hp = 55;
  host.combatant.maxHp = 80;
  host.combatant.block = 6;
  host.combatant.statuses.push_back(
      StatusView{StatusTypeId{1}, 3, std::nullopt});
  host.combatant.statuses.push_back(StatusView{StatusTypeId{2}, 1, 2u});
  host.energy = 3;
  host.ready = true;
  host.hand.push_back(
      CardView{CardInstanceId{1000}, CardDefinitionId{1}, false, 1});
  host.hand.push_back(
      CardView{CardInstanceId{1001}, CardDefinitionId{2}, true, 2});
  host.piles = PileCounts{7, 4, 1};
  host.potions = {PotionDefinitionId{101}, PotionDefinitionId{102},
                  PotionDefinitionId{101}};
  host.potionCapacity = 5;
  snapshot.players.push_back(host);

  PlayerView guest;
  guest.player = kGuestPlayer;
  guest.combatant.id = EntityId{101};
  guest.combatant.hp = 60;
  guest.combatant.maxHp = 70;
  guest.combatant.block = 0;
  guest.energy = 0;
  guest.ready = false;
  guest.piles = PileCounts{5, 0, 0};
  guest.potionCapacity = 3;
  snapshot.players.push_back(guest);

  EnemyView enemy;
  enemy.combatant.id = EntityId{900};
  enemy.combatant.hp = 30;
  enemy.combatant.maxHp = 45;
  enemy.combatant.block = 2;
  EnemyIntent intent;
  intent.moveId = 4;
  intent.targets.push_back(EntityId{100});
  intent.previews.push_back(
      IntentPreview{IntentKind::Attack, 9, 2, std::nullopt});
  intent.previews.push_back(
      IntentPreview{IntentKind::Status, 0, 1, StatusTypeId{1}});
  enemy.intent = intent;
  snapshot.enemies.push_back(enemy);

  EnemyView plainEnemy;
  plainEnemy.combatant.id = EntityId{901};
  plainEnemy.combatant.hp = 12;
  plainEnemy.combatant.maxHp = 12;
  snapshot.enemies.push_back(plainEnemy);

  ChoiceView choice;
  choice.request = ChoiceRequestId{5};
  choice.owner = kHostPlayer;
  choice.rule = TargetRule{TargetDomain::LivingEnemies, 1, 2};
  choice.options.push_back(EntityId{900});
  choice.options.push_back(CardInstanceId{1001});
  snapshot.pendingChoice = choice;
  snapshot.lastEvent = 42;
  return snapshot;
}

/***************************************************************************
  函数名称：MakeFrame
  功    能：构造状态帧。
  输入参数：无。
  返 回 值：战斗帧。
  说    明：处理过程中调用 MakeSnapshot。
 ***************************************************************************/
BattleFrame MakeFrame() {
  BattleFrame frame;
  frame.snapshot = MakeSnapshot();

  BattleEvent e;
  e.battle = BattleId{7};
  e.version = 12;

  e.sequence = 43;
  e.data = CardPlayedEvent{
      kHostPlayer,
      CardView{CardInstanceId{1000}, CardDefinitionId{1}, false, 1}};
  frame.events.push_back(e);
  e.sequence = 44;
  e.data = CardDrawnEvent{kGuestPlayer, CardView{CardInstanceId{1002},
                                                 CardDefinitionId{3}, true, 0}};
  frame.events.push_back(e);
  e.sequence = 45;
  e.data = CardMovedEvent{
      kHostPlayer,
      CardView{CardInstanceId{1000}, CardDefinitionId{1}, false, 1},
      CardZone::Hand, CardZone::Discard};
  frame.events.push_back(e);
  e.sequence = 46;
  e.data = PileReshuffledEvent{kGuestPlayer, 4};
  frame.events.push_back(e);
  e.sequence = 47;
  e.data = DamageAppliedEvent{EntityId{100}, EntityId{900}, DamageKind::Attack,
                              2, 7};
  frame.events.push_back(e);
  e.sequence = 48;
  e.data =
      DamageAppliedEvent{std::nullopt, EntityId{101}, DamageKind::Poison, 0, 3};
  frame.events.push_back(e);
  e.sequence = 49;
  e.data = StatusChangedEvent{EntityId{900}, StatusTypeId{1}, 4};
  frame.events.push_back(e);
  e.sequence = 50;
  EnemyIntentChangedEvent intentChanged;
  intentChanged.enemy = EntityId{900};
  EnemyIntent newIntent;
  newIntent.moveId = 5;
  newIntent.targets.push_back(EntityId{101});
  newIntent.previews.push_back(
      IntentPreview{IntentKind::Block, 6, 1, std::nullopt});
  intentChanged.intent = newIntent;
  e.data = intentChanged;
  frame.events.push_back(e);
  e.sequence = 51;
  intentChanged.intent.reset();
  e.data = intentChanged;
  frame.events.push_back(e);
  e.sequence = 52;
  e.data = EnemyDiedEvent{EntityId{900}};
  frame.events.push_back(e);
  e.sequence = 53;
  e.data = ReadyChangedEvent{kHostPlayer, true};
  frame.events.push_back(e);
  e.sequence = 54;
  e.data = PhaseChangedEvent{BattlePhase::EnemyAction, 3};
  frame.events.push_back(e);
  e.sequence = 55;
  ChoiceRequestedEvent choiceEvent;
  choiceEvent.choice.request = ChoiceRequestId{6};
  choiceEvent.choice.owner = kGuestPlayer;
  choiceEvent.choice.rule = TargetRule{TargetDomain::OwnHand, 0, 1};
  choiceEvent.choice.options.push_back(CardInstanceId{1002});
  e.data = choiceEvent;
  frame.events.push_back(e);
  e.sequence = 56;
  e.data = PlayerDiedEvent{kGuestPlayer};
  frame.events.push_back(e);
  e.sequence = 57;
  e.data = PlayerRevivedEvent{kGuestPlayer, 1, 70};
  frame.events.push_back(e);
  e.sequence = 58;
  e.data = BattleEndedEvent{BattleOutcome::Victory};
  frame.events.push_back(e);
  return frame;
}

/***************************************************************************
  函数名称：MakeSetup
  功    能：构造入场配置。
  输入参数：无。
  返 回 值：入场配置。
  说    明：供协议编解码相关用例使用。
 ***************************************************************************/
BattleSetup MakeSetup() {
  BattleSetup setup;
  setup.battle = BattleId{7};
  setup.seed = 123456789ull;
  RunPlayerState host;
  host.player = kHostPlayer;
  host.character = CharacterDefinitionId{1};
  host.hp = 80;
  host.maxHp = 80;
  host.permanentDeck.push_back(DeckEntry{CardDefinitionId{1}, false});
  host.permanentDeck.push_back(DeckEntry{CardDefinitionId{2}, true});
  host.relics.push_back(RelicDefinitionId{3});
  setup.players.push_back(host);
  RunPlayerState guest = host;
  guest.player = kGuestPlayer;
  guest.character = CharacterDefinitionId{2};
  setup.players.push_back(guest);
  setup.encounter.push_back(EnemyDefinitionId{10});
  setup.encounter.push_back(EnemyDefinitionId{11});
  return setup;
}

/***************************************************************************
  函数名称：MakeRoomState
  功    能：构造房间状态。
  输入参数：无。
  返 回 值：房间状态。
  说    明：供协议编解码相关用例使用。
 ***************************************************************************/
RoomState MakeRoomState() {
  RoomState state;
  state.room = 99;
  state.phase = RoomPhase::InBattle;
  state.players.push_back(RoomPlayer{kHostPlayer, "Host", true, true});
  state.players.push_back(RoomPlayer{kGuestPlayer, "Guest", false, false});
  state.battle = BattleId{7};
  return state;
}

/***************************************************************************
  函数名称：MakeEnvelope
  功    能：构造命令封装。
  输入参数：command：待提交的战斗操作；id：待定位的命令编号；sequence：消息序号。
  返 回 值：命令及其序号。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
CommandEnvelope MakeEnvelope(BattleCommand command, CommandId id,
                             ClientSequence sequence) {
  CommandEnvelope envelope;
  envelope.observed.battle = BattleId{7};
  envelope.observed.round = 3;
  envelope.observed.version = 12;
  envelope.claimedPlayer = kGuestPlayer;
  envelope.id = id;
  envelope.clientSequence = sequence;
  envelope.command = std::move(command);
  return envelope;
}

/***************************************************************************
  函数名称：RoundTrips
  功    能：轮次行程。
  输入参数：message：用于定位测试用例的提示文本；name：标识对象的名称。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 EncodeMessage、decoder.Append、decoder.Next。
 ***************************************************************************/
bool RoundTrips(const Message& message, const std::string& name) {
  std::vector<std::uint8_t> bytes = EncodeMessage(message);
  FrameDecoder decoder;
  decoder.Append(bytes.data(), bytes.size());
  FrameHeader header;
  std::vector<std::uint8_t> payload;
  const auto frameStatus = decoder.Next(&header, &payload);
  if (frameStatus != FrameStatus::Ok) {
    return Check(false, name + " (frame decode status " +
                            std::to_string(static_cast<int>(frameStatus)) +
                            ", bytes " + std::to_string(bytes.size()) + ")");
  }
  Message decoded;
  const DecodeStatus status =
      DecodeMessage(header.type, payload.data(), payload.size(), decoded);
  if (status != DecodeStatus::Ok) {
    return Check(false, name + " (payload decode)");
  }
  const bool same = EncodeMessage(decoded) == bytes &&
                    header.version == kProtocolVersion &&
                    header.payloadLength == payload.size();
  return Check(same, name);
}

}  // namespace

/***************************************************************************
  函数名称：RunProtocolCodecTests
  功    能：执行协议编解码测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 MakeFrame、MakeSnapshot、MakeSetup。
 ***************************************************************************/
bool RunProtocolCodecTests() {
  bool passed = true;

  const BattleFrame frame = MakeFrame();
  const BattleSnapshot snapshot = MakeSnapshot();
  const BattleSetup setup = MakeSetup();
  const RoomState room = MakeRoomState();

  passed &= RoundTrips(Message{JoinRoomRequest{99, true, "Guest"}},
                       "Codec: JoinRoomRequest round-trip");
  passed &= RoundTrips(Message{JoinRoomResponse{true, JoinRejectReason::None,
                                                room, kGuestPlayer}},
                       "Codec: JoinRoomResponse round-trip");
  passed &= RoundTrips(Message{RoomStateUpdate{room}},
                       "Codec: RoomStateUpdate round-trip");
  passed &=
      RoundTrips(Message{ReadyRequest{true}}, "Codec: ReadyRequest round-trip");
  passed &= RoundTrips(Message{StartBattleMessage{setup}},
                       "Codec: StartBattleMessage without map round-trip");
  {
    const BattleMapView map{2,
                            1,
                            {{1, 2, RoomType::Monster, true, {1, 2}},
                             {2, 1, RoomType::Event, true, {}},
                             {2, 3, RoomType::Elite, false, {}}}};
    passed &= RoundTrips(Message{StartBattleMessage{setup, map}},
                         "Codec: v10 branching battle map round-trip");
    const auto withoutMap = EncodePayload(StartBattleMessage{setup}, nullptr);
    const auto withMap = EncodePayload(StartBattleMessage{setup, map}, nullptr);
    const std::size_t mapOffset = withoutMap.size() - 1;
    const std::vector<std::uint8_t> expectedMapBytes{
        1, 2, 1, 0, 3, 0,              // 章节、当前位置、节点数
        1, 2, 0, 1, 2, 0, 1, 0, 2, 0,  // 楼层、列、类型、访问标记、后继数和边
        2, 1, 1, 1, 0, 0, 2, 3, 4, 0, 0, 0};
    passed &= Check(
        withoutMap.back() == 0 &&
            withMap.size() == mapOffset + expectedMapBytes.size() &&
            std::equal(withoutMap.begin(), withoutMap.end() - 1,
                       withMap.begin()) &&
            std::equal(expectedMapBytes.begin(), expectedMapBytes.end(),
                       withMap.begin() + mapOffset),
        "Codec: battle map suffix contains display fields only; setup bytes unchanged");

    auto rejects = [](const std::vector<std::uint8_t>& bytes) {
      Message decoded = PingMessage{45};
      return DecodeMessage(static_cast<std::uint16_t>(MessageType::StartBattle),
                           bytes.data(), bytes.size(),
                           decoded) == DecodeStatus::InvalidPayload &&
             std::holds_alternative<PingMessage>(decoded);
    };
    auto corrupt = [&](std::size_t offset, std::uint8_t byte) {
      auto bad = withMap;
      bad[mapOffset + offset] = byte;
      return rejects(bad);
    };
    passed &= Check(corrupt(0, 2), "Codec: map presence must be boolean");
    passed &= Check(corrupt(2, 3),
                    "Codec: map current must refer to an existing node");
    passed &= Check(corrupt(4, 65) && corrupt(4, 0),
                    "Codec: present map must contain one to 64 nodes");
    passed &= Check(corrupt(8, 8), "Codec: unknown map room type rejected");
    passed &= Check(corrupt(9, 2) && corrupt(19, 0),
                    "Codec: visit marker must be boolean and current visited");
    passed &= Check(corrupt(10, 65),
                    "Codec: excessive edge count rejected before allocation");
    passed &= Check(corrupt(12, 3) && corrupt(12, 0) && corrupt(14, 1),
                    "Codec: out-of-range, self, and duplicate edges rejected");
    auto truncated = withMap;
    truncated.pop_back();
    auto v9Payload = withoutMap;
    v9Payload.pop_back();
    passed &= Check(rejects(truncated) && rejects(v9Payload),
                    "Codec: truncated map and missing presence flag rejected");

    BattleMapView largest{1, 0, {}};
    largest.nodes.resize(kMaxBattleMapNodes,
                         {2, 1, RoomType::Dragon, false, {}});
    largest.nodes[0] = {1, 1, RoomType::Campfire, true, {63}};
    passed &= RoundTrips(Message{StartBattleMessage{setup, largest}},
                         "Codec: 64 nodes and last edge index round-trip");
    largest.nodes.push_back({3, 1, RoomType::Boss, false, {}});
    passed &= Check(EncodeMessage(StartBattleMessage{setup, largest}).empty(),
                    "Codec: encoder rejects more than 64 nodes");
    auto bad = map;
    bad.nodes[0].next = {63};
    passed &= Check(EncodeMessage(StartBattleMessage{setup, bad}).empty(),
                    "Codec: encoder rejects invalid edge");
    bad.current = 3;
    bad.nodes[0].next = {1};
    passed &= Check(EncodeMessage(StartBattleMessage{setup, bad}).empty(),
                    "Codec: encoder rejects invalid current");
  }

  passed &= RoundTrips(
      Message{CommandEnvelopeMessage{MakeEnvelope(
          PlayCardCommand{CardInstanceId{1000}, {EntityId{900}, EntityId{901}}},
          CommandId{1}, 1)}},
      "Codec: CommandEnvelope PlayCard round-trip");
  passed &= RoundTrips(Message{CommandEnvelopeMessage{
                           MakeEnvelope(EndTurnCommand{}, CommandId{2}, 2)}},
                       "Codec: CommandEnvelope EndTurn round-trip");
  passed &= RoundTrips(Message{CommandEnvelopeMessage{MakeEnvelope(
                           CancelEndTurnCommand{}, CommandId{3}, 3)}},
                       "Codec: CommandEnvelope CancelEndTurn round-trip");
  passed &=
      RoundTrips(Message{CommandEnvelopeMessage{MakeEnvelope(
                     ChooseTargetCommand{ChoiceRequestId{5}, {EntityId{900}}},
                     CommandId{4}, 4)}},
                 "Codec: CommandEnvelope ChooseTarget round-trip");
  passed &= RoundTrips(
      Message{CommandEnvelopeMessage{MakeEnvelope(
          ChooseCardsCommand{ChoiceRequestId{6}, {CardInstanceId{1000}}},
          CommandId{5}, 5)}},
      "Codec: CommandEnvelope ChooseCards round-trip");
  passed &= RoundTrips(
      Message{CommandEnvelopeMessage{MakeEnvelope(
          UsePotionCommand{PotionDefinitionId{102}, {}, 0}, CommandId{6}, 6)}},
      "Codec: UsePotion slot zero and no target round-trip");
  const Message enemyPotion = CommandEnvelopeMessage{MakeEnvelope(
      UsePotionCommand{PotionDefinitionId{201}, {EntityId{900}}, 2},
      CommandId{7}, 7)};
  {
    std::uint16_t type = 0;
    auto payload = EncodePayload(enemyPotion, &type);
    Message decoded;
    bool ok = DecodeMessage(type, payload.data(), payload.size(), decoded) ==
              DecodeStatus::Ok;
    if (ok) {
      const auto& command = std::get<UsePotionCommand>(
          std::get<CommandEnvelopeMessage>(decoded).envelope.command);
      ok = command.potion == PotionDefinitionId{201} && command.slot == 2u &&
           command.targets == std::vector<EntityId>{EntityId{900}};
    }
    passed &= Check(
        ok,
        "Codec: UsePotion preserves enemy target, definition, and exact slot");
    payload.resize(payload.size() - sizeof(std::uint32_t));
    passed &=
        Check(DecodeMessage(type, payload.data(), payload.size(), decoded) ==
                  DecodeStatus::InvalidPayload,
              "Codec: use potion payload without mandatory slot rejected");
    const Message oldPotion = CommandEnvelopeMessage{MakeEnvelope(
        UsePotionCommand{PotionDefinitionId{102}, {}}, CommandId{6}, 6)};
    passed &=
        Check(EncodePayload(oldPotion, nullptr).empty() &&
                  EncodeMessage(oldPotion).empty(),
              "Codec: local slotless command cannot be encoded for the wire");
  }

  CommandResult result;
  result.key = CommandKey{BattleId{7}, kGuestPlayer, CommandId{5}};
  result.state = CommandState::Resolved;
  result.error = CommandError::None;
  result.order = HostOrder{9};
  result.nextExpectedSequence = 6;
  result.version = 13;
  result.pendingChoice = ChoiceRequestId{8};
  passed &= RoundTrips(Message{CommandResultMessage{kGuestPlayer, result}},
                       "Codec: CommandResult round-trip with optionals");
  result.order.reset();
  result.pendingChoice.reset();
  result.state = CommandState::Rejected;
  result.error = CommandError::SequenceGap;
  passed &= RoundTrips(Message{CommandResultMessage{kHostPlayer, result}},
                       "Codec: CommandResult round-trip without optionals");

  passed &= RoundTrips(Message{BattleFrameMessage{frame}},
                       "Codec: BattleFrame round-trip with all events");
  passed &= RoundTrips(Message{SnapshotRequestMessage{BattleId{7}}},
                       "Codec: SnapshotRequest round-trip");
  passed &= RoundTrips(Message{SnapshotResponseMessage{snapshot}},
                       "Codec: SnapshotResponse round-trip");
  passed &= RoundTrips(
      Message{BattleStoppedMessage{BattleId{7}, BattleStopReason::RoomAborted}},
      "Codec: BattleStopped round-trip");
  passed &= RoundTrips(Message{PingMessage{0x123456789ABCDEF0ull}},
                       "Codec: Ping round-trip");
  passed &= RoundTrips(Message{PongMessage{0x123456789ABCDEF0ull}},
                       "Codec: Pong round-trip");
  passed &= RoundTrips(Message{ProtocolErrorMessage{409, "ready rejected"}},
                       "Codec: ProtocolError round-trip");

  // 定向字段校验：解码后的帧内容与原始值一致。
  {
    const std::vector<std::uint8_t> bytes =
        EncodeMessage(Message{BattleFrameMessage{frame}});
    FrameDecoder decoder;
    decoder.Append(bytes.data(), bytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    decoder.Next(&header, &payload);
    Message decoded;
    const DecodeStatus status =
        DecodeMessage(header.type, payload.data(), payload.size(), decoded);
    const BattleFrame& out = std::get<BattleFrameMessage>(decoded).frame;
    const BattleEvent& last = out.events.back();
    passed &= Check(
        status == DecodeStatus::Ok && out.events.size() == 16 &&
            out.snapshot.players.size() == 2 &&
            out.snapshot.players[0].potions == snapshot.players[0].potions &&
            out.snapshot.players[0].potionCapacity == 5 &&
            out.snapshot.players[1].potions.empty() &&
            out.snapshot.players[1].potionCapacity == 3 &&
            out.snapshot.pendingChoice.has_value() &&
            out.snapshot.pendingChoice->options.size() == 2 &&
            std::holds_alternative<CardInstanceId>(
                out.snapshot.pendingChoice->options[1]) &&
            out.snapshot.enemies[0].intent.has_value() &&
            out.snapshot.enemies[0].intent->previews.size() == 2 &&
            out.snapshot.enemies[1].intent.has_value() == false &&
            std::holds_alternative<BattleEndedEvent>(last.data) &&
            std::get<BattleEndedEvent>(last.data).outcome ==
                BattleOutcome::Victory &&
            last.sequence == 58 && out.snapshot.lastEvent == 42,
        "Codec: decoded BattleFrame keeps ordered events and optional fields");
  }

  {
    auto inspected = snapshot;
    inspected.privatePiles =
        PrivatePileView{kGuestPlayer,
                        {{CardDefinitionId{3}, false, 0},
                         {CardDefinitionId{3}, true, 1, 5, true, 1, 2}},
                        {{CardDefinitionId{5}, false, 2}},
                        {{CardDefinitionId{9}, true, 3}}};
    passed &= RoundTrips(Message{SnapshotResponseMessage{inspected}},
                         "Codec: private piles in recovery snapshot");
    passed &=
        RoundTrips(Message{BattleFrameMessage{BattleFrame{inspected, {}}}},
                   "Codec: private piles in versioned battle frame");
  }

  // 帧流：逐字节输入形成半包，仍能正确组装全部消息。
  {
    const std::vector<std::uint8_t> first =
        EncodeMessage(Message{PingMessage{1}});
    const std::vector<std::uint8_t> second =
        EncodeMessage(Message{ReadyRequest{true}});
    const std::vector<std::uint8_t> third =
        EncodeMessage(Message{BattleFrameMessage{frame}});
    std::vector<std::uint8_t> stream;
    stream.insert(stream.end(), first.begin(), first.end());
    stream.insert(stream.end(), second.begin(), second.end());
    stream.insert(stream.end(), third.begin(), third.end());

    FrameDecoder decoder;
    std::vector<Message> messages;
    for (std::uint8_t byte : stream) {
      decoder.Append(&byte, 1);
      while (true) {
        FrameHeader header;
        std::vector<std::uint8_t> payload;
        const FrameStatus status = decoder.Next(&header, &payload);
        if (status == FrameStatus::NeedMore) {
          break;
        }
        if (status != FrameStatus::Ok) {
          passed &= Check(false, "FrameDecoder: byte-by-byte unexpected error");
          break;
        }
        Message message;
        if (DecodeMessage(header.type, payload.data(), payload.size(),
                          message) != DecodeStatus::Ok) {
          passed &= Check(false, "FrameDecoder: byte-by-byte payload decode");
          break;
        }
        messages.push_back(std::move(message));
      }
    }
    passed &= Check(
        messages.size() == 3 && EncodeMessage(messages[0]) == first &&
            EncodeMessage(messages[1]) == second &&
            EncodeMessage(messages[2]) == third && decoder.BufferedBytes() == 0,
        "FrameDecoder: byte-by-byte half packets assemble three messages");

    // 粘包：一次写入全部字节，连续取出三帧后返回 NeedMore。
    decoder.Reset();
    decoder.Append(stream.data(), stream.size());
    int count = 0;
    while (true) {
      FrameHeader header;
      std::vector<std::uint8_t> payload;
      const FrameStatus status = decoder.Next(&header, &payload);
      if (status == FrameStatus::NeedMore) {
        break;
      }
      if (status != FrameStatus::Ok) {
        break;
      }
      ++count;
    }
    FrameHeader tail;
    std::vector<std::uint8_t> tailPayload;
    passed &=
        Check(count == 3 &&
                  decoder.Next(&tail, &tailPayload) == FrameStatus::NeedMore &&
                  decoder.BufferedBytes() == 0,
              "FrameDecoder: coalesced packets yield all frames then NeedMore");
  }

  // 边界：非法魔数。
  {
    std::vector<std::uint8_t> bytes = EncodeMessage(Message{PingMessage{1}});
    bytes[0] = 'X';
    FrameDecoder decoder;
    decoder.Append(bytes.data(), bytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    const FrameStatus firstStatus = decoder.Next(&header, &payload);
    passed &=
        Check(firstStatus == FrameStatus::InvalidMagic &&
                  decoder.Next(&header, &payload) == FrameStatus::InvalidMagic,
              "FrameDecoder: bad magic is rejected and sticky");
  }

  // v12 标签 18 支持两种形式往返，拒绝非法可见范围或负载结构。
  {
    BattleFrameMessage frame;
    const CardView card{
        CardInstanceId{81}, CardDefinitionId{4}, true, 3, 2, true, 0x0B, 3};
    frame.frame.events.push_back(
        {BattleId{7}, 1, 1,
         CardChangedEvent{kGuestPlayer, CardChangeKind::Acquired, card,
                          CardZone::Discard, std::nullopt}});
    passed &= RoundTrips(Message{frame}, "v12 acquired card");
    auto& changed = std::get<CardChangedEvent>(frame.frame.events.back().data);
    changed.kind = CardChangeKind::Transformed;
    changed.zone = CardZone::Exhaust;
    changed.previous = DeckEntry{CardDefinitionId{4}, false};
    passed &= RoundTrips(Message{frame}, "v12 same-definition form change");

    constexpr auto type = static_cast<std::uint16_t>(MessageType::BattleFrame);
    const auto payload = EncodePayload(Message{frame}, nullptr);
    // 末尾事件从标签起依次为标签 1、拥有者 8、类型 1、牌面 24、牌区 1、旧形态标记 1 和旧形态 5 字节。
    constexpr std::size_t tagFromEnd = 41, kindFromEnd = 32, zoneFromEnd = 7;
    Message decoded;
    const auto decodedOk = DecodeMessage(type, payload.data(), payload.size(),
                                         decoded) == DecodeStatus::Ok;
    passed &= Check(decodedOk && payload.size() >= tagFromEnd &&
                        payload[payload.size() - tagFromEnd] == 18,
                    "CardChanged uses tag 18");
    if (decodedOk && payload.size() >= tagFromEnd) {
      const auto& event = std::get<CardChangedEvent>(
          std::get<BattleFrameMessage>(decoded).frame.events.front().data);
      passed &=
          Check(event.player == kGuestPlayer &&
                    event.kind == CardChangeKind::Transformed &&
                    event.zone == CardZone::Exhaust && event.previous &&
                    event.previous->definition == card.definition &&
                    !event.previous->upgraded && event.card.id == card.id &&
                    event.card.definition == card.definition &&
                    event.card.upgraded && event.card.energyCost == 3 &&
                    event.card.infection == 2 && event.card.inky &&
                    event.card.addedKeywords == 0x0B && event.card.replay == 3,
                "CardChanged preserves all value fields");
      const auto rejects = [&](std::size_t fromEnd, std::uint8_t value,
                               std::size_t trim = 0) {
        auto bad = payload;
        bad[bad.size() - fromEnd] = value;
        bad.resize(bad.size() - trim);
        return DecodeMessage(type, bad.data(), bad.size(), decoded) ==
               DecodeStatus::InvalidPayload;
      };
      passed &= Check(
          rejects(zoneFromEnd, static_cast<std::uint8_t>(CardZone::Draw)) &&
              rejects(zoneFromEnd,
                      static_cast<std::uint8_t>(CardZone::Resolving)) &&
              rejects(kindFromEnd, 99) &&
              rejects(kindFromEnd,
                      static_cast<std::uint8_t>(CardChangeKind::Acquired)) &&
              rejects(6, 0, 5) && rejects(1, 1) && rejects(1, 2),
          "CardChanged decoder rejects hidden zones, unknown kinds, and inconsistent previous forms");
    }
    changed.zone = CardZone::Draw;
    passed &= Check(EncodeMessage(Message{frame}).empty(),
                    "CardChanged encoder cannot serialize a hidden draw card");
    changed.zone = CardZone::Hand;
    changed.previous.reset();
    passed &= Check(EncodeMessage(Message{frame}).empty(),
                    "CardChanged encoder requires previous for transform");
  }

  // 边界：不支持的协议版本。
  for (std::uint16_t oldVersion = 9; oldVersion < kProtocolVersion;
       ++oldVersion) {
    std::vector<std::uint8_t> bytes = EncodeMessage(Message{PingMessage{1}});
    bytes[4] = static_cast<std::uint8_t>(oldVersion);
    bytes[5] = static_cast<std::uint8_t>(oldVersion >> 8);
    FrameDecoder decoder;
    decoder.Append(bytes.data(), kFrameHeaderBytes);
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    const FrameStatus status = decoder.Next(&header, &payload);
    passed &= Check(
        status == FrameStatus::UnsupportedVersion && payload.empty() &&
            decoder.Next(&header, &payload) == FrameStatus::UnsupportedVersion,
        "FrameDecoder: old frame rejected before its payload and stays rejected");
  }

  // 边界：未知消息类型。
  {
    std::vector<std::uint8_t> bytes = EncodeMessage(Message{PingMessage{1}});
    bytes[6] = 99;
    bytes[7] = 0;
    FrameDecoder decoder;
    decoder.Append(bytes.data(), bytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    passed &=
        Check(decoder.Next(&header, &payload) == FrameStatus::UnknownMessage,
              "FrameDecoder: unknown message type rejected");
  }

  // 边界：负载长度超过上限，在收到完整负载前就拒绝。
  {
    BinaryWriter writer;
    writer.Raw(reinterpret_cast<const std::uint8_t*>("CTSP"), 4);
    writer.U16(kProtocolVersion);
    writer.U16(static_cast<std::uint16_t>(MessageType::Ping));
    writer.U32(kMaxPayloadBytes + 1);
    FrameDecoder decoder;
    const std::vector<std::uint8_t>& headerBytes = writer.Data();
    decoder.Append(headerBytes.data(), headerBytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    passed &=
        Check(decoder.Next(&header, &payload) == FrameStatus::PayloadTooLarge,
              "FrameDecoder: oversized payload header rejected immediately");
  }

  // 负载解码边界：截断、尾随字节、非法布尔值、非法枚举/标签、超长字符串、超长集合。
  {
    std::vector<std::uint8_t> payload;
    Message message;

    const std::vector<std::uint8_t> pingPayload =
        EncodePayload(Message{PingMessage{9}}, nullptr);
    passed &= Check(DecodeMessage(static_cast<std::uint16_t>(MessageType::Ping),
                                  pingPayload.data(), 3,
                                  message) == DecodeStatus::InvalidPayload,
                    "Codec: truncated payload rejected");

    BinaryWriter trailing;
    trailing.U64(9);
    trailing.U8(0);
    passed &=
        Check(DecodeMessage(static_cast<std::uint16_t>(MessageType::Ping),
                            trailing.Data().data(), trailing.Data().size(),
                            message) == DecodeStatus::InvalidPayload,
              "Codec: trailing payload bytes rejected");

    const std::uint8_t invalidBool = 2;
    passed &= Check(
        DecodeMessage(static_cast<std::uint16_t>(MessageType::ReadyRequest),
                      &invalidBool, 1, message) == DecodeStatus::InvalidPayload,
        "Codec: invalid boolean byte rejected");

    BinaryWriter badTag;
    badTag.U64(7);
    badTag.U32(1);
    badTag.U64(1);
    badTag.U64(2);
    badTag.U64(1);
    badTag.U8(9);
    passed &= Check(
        DecodeMessage(static_cast<std::uint16_t>(MessageType::CommandEnvelope),
                      badTag.Data().data(), badTag.Data().size(),
                      message) == DecodeStatus::InvalidPayload,
        "Codec: unknown command variant tag rejected");

    BinaryWriter badPhase;
    badPhase.U64(99);
    badPhase.U8(50);
    badPhase.U32(0);
    badPhase.Bool(false);
    passed &= Check(
        DecodeMessage(static_cast<std::uint16_t>(MessageType::RoomStateUpdate),
                      badPhase.Data().data(), badPhase.Data().size(),
                      message) == DecodeStatus::InvalidPayload,
        "Codec: unknown enum value rejected");

    BinaryWriter longString;
    longString.U64(1);
    longString.Bool(true);
    longString.U32(static_cast<std::uint32_t>(kMaxStringBytes + 1));
    std::vector<std::uint8_t> stringBytes(kMaxStringBytes + 1, 'a');
    longString.Raw(stringBytes.data(), stringBytes.size());
    passed &= Check(
        DecodeMessage(static_cast<std::uint16_t>(MessageType::JoinRoomRequest),
                      longString.Data().data(), longString.Data().size(),
                      message) == DecodeStatus::InvalidPayload,
        "Codec: overlong string rejected");

    BinaryWriter hugeCollection;
    hugeCollection.U64(99);
    hugeCollection.U8(0);
    hugeCollection.U32(1000);
    passed &=
        Check(DecodeMessage(
                  static_cast<std::uint16_t>(MessageType::RoomStateUpdate),
                  hugeCollection.Data().data(), hugeCollection.Data().size(),
                  message) == DecodeStatus::InvalidPayload,
              "Codec: collection larger than remaining bytes rejected");

    passed &= Check(DecodeMessage(999, pingPayload.data(), pingPayload.size(),
                                  message) == DecodeStatus::UnknownType,
                    "Codec: unknown payload type reported separately");
  }

  // 定向字段：命令消息解码字段一致。
  {
    const std::vector<std::uint8_t> bytes =
        EncodeMessage(Message{CommandEnvelopeMessage{
            MakeEnvelope(PlayCardCommand{CardInstanceId{1000}, {EntityId{900}}},
                         CommandId{11}, 4)}});
    FrameDecoder decoder;
    decoder.Append(bytes.data(), bytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    decoder.Next(&header, &payload);
    Message decoded;
    DecodeMessage(header.type, payload.data(), payload.size(), decoded);
    const CommandEnvelope& envelope =
        std::get<CommandEnvelopeMessage>(decoded).envelope;
    const PlayCardCommand* play =
        std::get_if<PlayCardCommand>(&envelope.command);
    passed &= Check(
        play != nullptr && envelope.claimedPlayer == kGuestPlayer &&
            envelope.id == CommandId{11} && envelope.clientSequence == 4 &&
            envelope.observed.battle == BattleId{7} &&
            envelope.observed.round == 3 && envelope.observed.version == 12 &&
            play->card == CardInstanceId{1000} && play->targets.size() == 1 &&
            play->targets[0] == EntityId{900},
        "Codec: decoded CommandEnvelope matches sender fields");
  }

  // 定向回归：协议 v5 新增的事件、阶段、选牌域、卡牌选项与伤害种类。
  {
    BattleFrame v5;
    v5.snapshot.stamp.battle = BattleId{7};
    v5.snapshot.stamp.round = 1;
    v5.snapshot.stamp.version = 2;
    v5.snapshot.phase = BattlePhase::PlayerAction;
    EnemyView enemy;
    enemy.combatant.id = EntityId{900};
    enemy.combatant.hp = 500;
    enemy.combatant.maxHp = 500;
    enemy.phase = 2;
    v5.snapshot.enemies.push_back(enemy);
    ChoiceView choice;
    choice.request = ChoiceRequestId{3};
    choice.owner = kHostPlayer;
    choice.rule = TargetRule{TargetDomain::OwnDiscard, 1, 1};
    choice.options.push_back(CardInstanceId{1002});
    choice.cardOptions.push_back(
        CardView{CardInstanceId{1002}, CardDefinitionId{3}, true, 0});
    v5.snapshot.pendingChoice = choice;
    v5.snapshot.lastEvent = 6;

    BattleEvent event;
    event.battle = BattleId{7};
    event.version = 2;
    event.sequence = 1;
    event.data = EnergyGainedEvent{kHostPlayer, 2};
    v5.events.push_back(event);
    event.sequence = 2;
    event.data = HpHealedEvent{kGuestPlayer, 5};
    v5.events.push_back(event);
    event.sequence = 3;
    event.data = DamageAppliedEvent{EntityId{100}, EntityId{900},
                                    DamageKind::NonAttack, 2, 5};
    v5.events.push_back(event);
    event.sequence = 4;
    event.data = DamageAppliedEvent{EntityId{100}, EntityId{900},
                                    DamageKind::HpLoss, 0, 2};
    v5.events.push_back(event);
    event.sequence = 5;
    event.data = DamageAppliedEvent{EntityId{100}, EntityId{900},
                                    DamageKind::Retaliation, 0, 3};
    v5.events.push_back(event);
    event.sequence = 6;
    event.data = EnemyPhaseChangedEvent{EntityId{900}, 2, 500, 500};
    v5.events.push_back(event);

    const std::vector<std::uint8_t> bytes =
        EncodeMessage(Message{BattleFrameMessage{v5}});
    FrameDecoder decoder;
    decoder.Append(bytes.data(), bytes.size());
    FrameHeader header;
    std::vector<std::uint8_t> payload;
    Message decoded;
    const FrameStatus frameStatus = decoder.Next(&header, &payload);
    DecodeStatus status = DecodeStatus::InvalidPayload;
    if (frameStatus == FrameStatus::Ok) {
      status =
          DecodeMessage(header.type, payload.data(), payload.size(), decoded);
    }
    const bool ok = frameStatus == FrameStatus::Ok &&
                    status == DecodeStatus::Ok &&
                    EncodeMessage(decoded) == bytes;
    if (ok) {
      const BattleFrame& out = std::get<BattleFrameMessage>(decoded).frame;
      const auto& gotChoice = *out.snapshot.pendingChoice;
      passed &= Check(
          out.snapshot.enemies.size() == 1 &&
              out.snapshot.enemies[0].phase == 2 &&
              gotChoice.rule.domain == TargetDomain::OwnDiscard &&
              gotChoice.cardOptions.size() == 1 &&
              gotChoice.cardOptions[0].id == CardInstanceId{1002} &&
              gotChoice.cardOptions[0].upgraded && out.events.size() == 6 &&
              std::holds_alternative<EnergyGainedEvent>(out.events[0].data) &&
              std::get<EnergyGainedEvent>(out.events[0].data).amount == 2 &&
              std::holds_alternative<HpHealedEvent>(out.events[1].data) &&
              std::get<HpHealedEvent>(out.events[1].data).player ==
                  kGuestPlayer &&
              std::get<DamageAppliedEvent>(out.events[2].data).kind ==
                  DamageKind::NonAttack &&
              std::get<DamageAppliedEvent>(out.events[3].data).kind ==
                  DamageKind::HpLoss &&
              std::get<DamageAppliedEvent>(out.events[4].data).kind ==
                  DamageKind::Retaliation &&
              std::holds_alternative<EnemyPhaseChangedEvent>(
                  out.events[5].data) &&
              std::get<EnemyPhaseChangedEvent>(out.events[5].data).hp == 500,
          "Codec: v5 frame fields and new events round-trip");
    } else {
      passed &= Check(false, "Codec: v5 frame failed to decode");
    }
  }
  {
    const TargetDomain domains[] = {
        TargetDomain::OwnDiscard, TargetDomain::OwnExhaust,
        TargetDomain::OwnDraw, TargetDomain::OtherLivingPlayers};
    for (const TargetDomain domain : domains) {
      BattleFrame frame;
      frame.snapshot.stamp.battle = BattleId{7};
      frame.snapshot.stamp.version = 1;
      ChoiceView choice;
      choice.rule = TargetRule{domain, 1, 1};
      choice.options.push_back(EntityId{100});
      frame.snapshot.pendingChoice = choice;
      const std::vector<std::uint8_t> bytes =
          EncodeMessage(Message{BattleFrameMessage{frame}});
      FrameDecoder decoder;
      decoder.Append(bytes.data(), bytes.size());
      FrameHeader header;
      std::vector<std::uint8_t> payload;
      Message decoded;
      const FrameStatus frameStatus = decoder.Next(&header, &payload);
      DecodeStatus status = DecodeStatus::InvalidPayload;
      if (frameStatus == FrameStatus::Ok) {
        status =
            DecodeMessage(header.type, payload.data(), payload.size(), decoded);
      }
      passed &= Check(
          frameStatus == FrameStatus::Ok && status == DecodeStatus::Ok &&
              std::get<BattleFrameMessage>(decoded)
                      .frame.snapshot.pendingChoice->rule.domain == domain,
          "Codec: v5 target domain round-trip");
    }
  }

  // v9 的所有卡牌视图均携带实例修正、感染和墨迹。
  {
    const CardView a{CardInstanceId{1000}, CardDefinitionId{1}, false, 1, 2};
    const CardView b{
        CardInstanceId{1001}, CardDefinitionId{1}, true, 0, 4, true, 0x0F, 32};
    const CardView drawn{
        CardInstanceId{1002}, CardDefinitionId{2}, false, 2, 0, false, 0x02, 1};
    const CardView moved{
        CardInstanceId{1003}, CardDefinitionId{3}, true, 1, 3, true, 0x04, 7};
    BattleSnapshot snap = MakeSnapshot();
    snap.players[0].hand = {a, b};
    ChoiceView choice;
    choice.owner = kHostPlayer;
    choice.rule = {TargetDomain::OwnHand, 1, 1};
    choice.options = {b.id};
    choice.cardOptions = {b};
    snap.pendingChoice = choice;
    const auto checkCard = [](const CardView& card, const CardView& expected) {
      return card.id == expected.id && card.definition == expected.definition &&
             card.upgraded == expected.upgraded &&
             card.energyCost == expected.energyCost &&
             card.infection == expected.infection &&
             card.inky == expected.inky &&
             card.addedKeywords == expected.addedKeywords &&
             card.replay == expected.replay;
    };
    const auto checkSnapshot = [&](const BattleSnapshot& recovered) {
      return recovered.players.size() == snap.players.size() &&
             recovered.players[0].hand.size() == 2 &&
             checkCard(recovered.players[0].hand[0], a) &&
             checkCard(recovered.players[0].hand[1], b) &&
             recovered.pendingChoice &&
             recovered.pendingChoice->cardOptions.size() == 1 &&
             checkCard(recovered.pendingChoice->cardOptions[0], b);
    };
    const auto verify = [](const Message& input, Message& output) {
      const auto bytes = EncodeMessage(input);
      FrameDecoder decoder;
      decoder.Append(bytes.data(), bytes.size());
      FrameHeader header;
      std::vector<std::uint8_t> payload;
      return decoder.Next(&header, &payload) == FrameStatus::Ok &&
             header.version == kProtocolVersion &&
             DecodeMessage(header.type, payload.data(), payload.size(),
                           output) == DecodeStatus::Ok &&
             EncodeMessage(output) == bytes;
    };
    Message output;
    passed &= Check(
        verify(Message{SnapshotResponseMessage{snap}}, output) &&
            checkSnapshot(std::get<SnapshotResponseMessage>(output).snapshot),
        "Codec: v9 snapshot recovery preserves hand and choice cards");

    const auto battle = snap.stamp.battle;
    const auto version = snap.stamp.version;
    const BattleFrame frame{
        snap,
        {{battle, version, 39, CardPlayedEvent{kHostPlayer, b}},
         {battle, version, 40, CardDrawnEvent{kHostPlayer, drawn}},
         {battle, version, 41,
          CardMovedEvent{kHostPlayer, moved, CardZone::Hand,
                         CardZone::Discard}},
         {battle, version, 42, ChoiceRequestedEvent{choice}}}};
    bool ok = verify(Message{BattleFrameMessage{frame}}, output);
    if (ok) {
      const auto& restored = std::get<BattleFrameMessage>(output).frame;
      ok = checkSnapshot(restored.snapshot) && restored.events.size() == 4;
      if (ok) {
        const auto* played =
            std::get_if<CardPlayedEvent>(&restored.events[0].data);
        const auto* draw =
            std::get_if<CardDrawnEvent>(&restored.events[1].data);
        const auto* move =
            std::get_if<CardMovedEvent>(&restored.events[2].data);
        const auto* requested =
            std::get_if<ChoiceRequestedEvent>(&restored.events[3].data);
        ok = played && checkCard(played->card, b) && draw &&
             checkCard(draw->card, drawn) && move &&
             checkCard(move->card, moved) && move->from == CardZone::Hand &&
             move->to == CardZone::Discard && requested &&
             requested->choice.cardOptions.size() == 1 &&
             checkCard(requested->choice.cardOptions[0], b);
      }
    }
    passed &= Check(
        ok,
        "Codec: v9 battle frame preserves snapshot and played, drawn, moved, and choice cards");

    snap.players[0].hand[0].infection = -1;
    const auto badPayload =
        EncodePayload(Message{SnapshotResponseMessage{snap}}, nullptr);
    passed &= Check(
        DecodeMessage(static_cast<std::uint16_t>(MessageType::SnapshotResponse),
                      badPayload.data(), badPayload.size(),
                      output) == DecodeStatus::InvalidPayload,
        "Codec: v9 still rejects negative infection");

    // 单个出牌事件以牌面结尾，末尾字段为墨迹标记、关键词掩码和重放次数。直接篡改字节检验读取器。
    constexpr auto frameType =
        static_cast<std::uint16_t>(MessageType::BattleFrame);
    auto payload = EncodePayload(
        Message{BattleFrameMessage{{{}, {frame.events[0]}}}}, nullptr);
    const auto size = payload.size();
    const bool hasCardTail = size >= 3 && payload[size - 3] == 1 &&
                             payload[size - 2] == 0x0F &&
                             payload[size - 1] == 32;
    passed &=
        Check(hasCardTail,
              "Codec: v9 appends keyword mask and replay bytes after Ink");
    if (hasCardTail) {
      passed &= Check(DecodeMessage(frameType, payload.data(), size - 2,
                                    output) == DecodeStatus::InvalidPayload,
                      "Codec: v8 CardView payload cannot be read as v9");
      passed &= Check(DecodeMessage(frameType, payload.data(), size - 1,
                                    output) == DecodeStatus::InvalidPayload,
                      "Codec: missing replay byte rejected");
      payload[size - 2] = 0x1F;
      passed &= Check(DecodeMessage(frameType, payload.data(), size, output) ==
                          DecodeStatus::InvalidPayload,
                      "Codec: unknown high keyword bit rejected");
      payload[size - 2] = 0x0F;
      payload[size - 1] = 33;
      passed &= Check(DecodeMessage(frameType, payload.data(), size, output) ==
                          DecodeStatus::InvalidPayload,
                      "Codec: replay count above 32 rejected");
    }
  }

  // 协助事件携带贡献席位，区别于实体或目标编号。
  {
    BattleFrame frame{
        MakeSnapshot(),
        {{BattleId{7}, 12, 42, AllyAttackAssistEvent{kGuestPlayer, 5, 0}}}};
    constexpr auto type = static_cast<std::uint16_t>(MessageType::BattleFrame);
    const auto verify = [&](AllyAttackAssistEvent event, bool valid) {
      frame.events.front().data = event;
      const auto payload =
          EncodePayload(Message{BattleFrameMessage{frame}}, nullptr);
      Message output;
      const auto status =
          DecodeMessage(type, payload.data(), payload.size(), output);
      if (!valid) return status == DecodeStatus::InvalidPayload;
      if (status != DecodeStatus::Ok) return false;
      const auto& events = std::get<BattleFrameMessage>(output).frame.events;
      const auto* aid =
          events.size() == 1
              ? std::get_if<AllyAttackAssistEvent>(&events.front().data)
              : nullptr;
      return aid && aid->player == event.player &&
             aid->prevented == event.prevented && aid->bonus == event.bonus;
    };
    passed &= Check(
        verify({kGuestPlayer, 5, 0}, true) && verify({kHostPlayer, 0, 9}, true),
        "Codec: battle assist preserves the seat and each type of contribution");
    passed &= Check(verify({kGuestPlayer, -1, 5}, false) &&
                        verify({kHostPlayer, 5, -1}, false) &&
                        verify({kHostPlayer, 0, 0}, false),
                    "Codec: negative and empty battle assists rejected");
  }

  // 恢复时携带完整有序库存，保留各项及顺序。
  {
    constexpr auto type =
        static_cast<std::uint16_t>(MessageType::SnapshotResponse);
    auto snap = MakeSnapshot();
    auto payload =
        EncodePayload(Message{SnapshotResponseMessage{snap}}, nullptr);
    Message output;
    bool ok = DecodeMessage(type, payload.data(), payload.size(), output) ==
              DecodeStatus::Ok;
    if (ok) {
      const auto& recovered =
          std::get<SnapshotResponseMessage>(output).snapshot.players;
      ok = recovered.size() == 2 &&
           recovered[0].potions == snap.players[0].potions &&
           recovered[0].potionCapacity == 5 && recovered[1].potions.empty() &&
           recovered[1].potionCapacity == 3;
    }
    passed &= Check(
        ok,
        "Codec: snapshot recovers ordered duplicate potions and each seat's capacity");
    snap.players[0].potionCapacity = 2;
    payload = EncodePayload(Message{SnapshotResponseMessage{snap}}, nullptr);
    passed &= Check(DecodeMessage(type, payload.data(), payload.size(),
                                  output) == DecodeStatus::InvalidPayload,
                    "Codec: snapshot potion inventory cannot exceed capacity");
  }

  // E05 可扩展整份搜索候选列表。当前选择及其请求事件均须完整放入数据包。
  {
    constexpr std::uint32_t candidates = 16384;
    auto snap = MakeSnapshot();
    snap.players[0].hand.clear();
    snap.players[0].piles = {candidates, 0, 0};
    snap.privatePiles = PrivatePileView{
        kHostPlayer,
        std::vector<PileCardFace>(candidates,
                                  PileCardFace{CardDefinitionId{1}, false, 1}),
        {},
        {}};
    ChoiceView choice;
    choice.owner = kHostPlayer;
    choice.rule = {TargetDomain::OwnDraw, 1, 1};
    choice.options.reserve(candidates);
    choice.cardOptions.reserve(candidates);
    for (std::uint32_t i = 1; i <= candidates; ++i) {
      choice.options.emplace_back(CardInstanceId{i});
      choice.cardOptions.push_back(
          {CardInstanceId{i}, CardDefinitionId{1}, false, 1, 0});
    }
    snap.pendingChoice = choice;
    const BattleFrame frame{snap,
                            {{snap.stamp.battle, snap.stamp.version,
                              snap.lastEvent, ChoiceRequestedEvent{choice}}}};
    passed &=
        RoundTrips(Message{BattleFrameMessage{frame}},
                   "Codec: E05 large choice frame retains every candidate");
    passed &= RoundTrips(Message{SnapshotResponseMessage{snap}},
                         "Codec: E05 large choice resumes from snapshot");
  }

  return passed;
}

}  // namespace cts::test
