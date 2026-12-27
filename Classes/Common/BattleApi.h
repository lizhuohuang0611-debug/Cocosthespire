#pragma once

// C 侧引用 cts::battle 的公共契约。
// A 的正式头文件已落地（P5A），原先的镜像定义全部删除，只保留命名空间别名。
// 契约入口：Common/Ids.h、Core/Contracts/BattleTypes.h、
//           Core/Contracts/ContentProvider.h、BattleProtocol.h、BattleSystem.h。

#include "Common/Ids.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/BattleProtocol.h"
#include "Core/Contracts/BattleTypes.h"
#include "Core/Contracts/ContentProvider.h"

namespace cocosthespire {

namespace battle = ::cts::battle;

}  // namespace cocosthespire
