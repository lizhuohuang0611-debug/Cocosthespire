/***************************************************************************
  文件名称：BattleApi.h
  功    能：声明用于为界面提供战斗契约类型的接口和数据类型。
  调用关系：IBattleViewClient、RelicInfo、TutorialController 引用本文件的声明，
            主要使用 Ids、BattleSystem、BattleProtocol 中的声明。
  说    明：使用 Ids、BattleSystem 定义的类型表达应用公共层数据。
 ***************************************************************************/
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
