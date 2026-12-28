/***************************************************************************
  文件名称：Constants.h
  功    能：声明用于统一界面设计尺寸及公共常量的接口和数据类型。
  调用关系：AppDelegate、Display、BattleScene 引用本文件的声明。
  说    明：定义应用公共层使用的Constants数据。
 ***************************************************************************/
#pragma once

namespace cocosthespire {

// 设计分辨率：所有界面坐标以该尺寸为基准，窗口按 SHOW_ALL 等比缩放。
constexpr float kDesignWidth = 1280.0f;
constexpr float kDesignHeight = 720.0f;

}  // namespace cocosthespire
