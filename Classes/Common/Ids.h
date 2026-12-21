#ifndef COCOSTHESPIRE_CLASSES_COMMON_IDS_H_
#define COCOSTHESPIRE_CLASSES_COMMON_IDS_H_

#include <cstdint>

namespace cts::battle
{

    // 强类型 ID 可以防止不同用途的标识符被意外混用。
    // 战斗 ID 用于区分不同场次的战斗，重新开战时也应分配新的 ID。
    enum class BattleId : std::uint64_t
    {
    };

    // 标识整个冒险过程中的玩家身份，与战斗实体身份相互独立。
    enum class PlayerId : std::uint64_t
    {
    };

    // 标识本场战斗中的实体，包括玩家操控的角色和敌人。
    enum class EntityId : std::uint64_t
    {
    };

    // 标识已发布的战斗状态版本；P0.2 暂时只存储该值。
    using BattleVersion = std::uint64_t;

    /***************************************************************************
     类型名称：CardInstanceId
    功    能：唯一标识本场战斗中的一份具体卡牌。
    说    明：牌区、出牌命令和实例表使用该 ID，而不是定义 ID。
    ***************************************************************************/
    enum class CardInstanceId : std::uint64_t
    {
    };

    /***************************************************************************
      类型名称：CardDefinitionId
      功    能：标识静态卡牌定义，同种卡的多份实例可共用。
      说    明：由内容模块登记，核心按 ID 获取定义。
     ***************************************************************************/
    enum class CardDefinitionId : std::uint32_t
    {
    };

    /***************************************************************************
      类型名称：PotionDefinitionId
      功    能：标识静态药水定义，供战斗内用药命令引用。
      说    明：由内容模块登记，核心按 ID 获取效果与目标规则。
     ***************************************************************************/
    enum class PotionDefinitionId : std::uint32_t
    {
    };

    /***************************************************************************
      类型名称：StatusTypeId
      功    能：标识状态效果类型，供 ApplyStatusSpec 引用。
      说    明：当前只定义身份，尚不结算状态。
     ***************************************************************************/
    enum class StatusTypeId : std::uint32_t
    {
    };

    /***************************************************************************
      类型名称：ContentRuleId
      功    能：标识内容扩展规则，供 CustomEffectSpec 引用。
      说    明：当前只定义身份，尚不执行扩展规则。
     ***************************************************************************/
    enum class ContentRuleId : std::uint32_t
    {
    };

/***************************************************************************
  类型名称：ChoiceRequestId
  功    能：标识本场唯一的中途选择请求。
  说    明：由房主 Core 单调分配，跨场配合 BattleId 使用。
 ***************************************************************************/
enum class ChoiceRequestId : std::uint64_t {};
/***************************************************************************
  类型名称：CommandId
  功    能：标识一个席位的一条客户端命令
  说    明：同一 BattleId 与 PlayerId 内唯一。
 ***************************************************************************/
enum class CommandId : std::uint64_t {};

// 以下计数器用于房主受理顺序、每席位连续序号及公开事件序号。
using ClientSequence = std::uint64_t;
using HostOrder = std::uint64_t;
using EventSequence = std::uint64_t;
} // namespace cts::battle

#endif // COCOSTHESPIRE_CLASSES_COMMON_IDS_H_
