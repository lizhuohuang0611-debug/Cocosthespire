#pragma once

// 窗口显示模式：全屏 / 窗口化切换（仅 Windows 桌面）。
// 设计分辨率固定 1280×720，切换显示模式时由 SHOW_ALL 负责等比缩放。

namespace cocosthespire {

bool IsFullscreen();
bool ToggleFullscreen();

}  // namespace cocosthespire
