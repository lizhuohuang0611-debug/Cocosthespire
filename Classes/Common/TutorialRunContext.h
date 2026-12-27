#pragma once

#include <memory>

#include "Common/GameSession.h"
#include "Common/TutorialController.h"

namespace cocosthespire {

// 活动场景共享此对象，常规单例保持不变。
struct TutorialRunContext {
  std::unique_ptr<GameSession> session;
  TutorialController controller;
  bool exiting = false;
};

}  // namespace cocosthespire
