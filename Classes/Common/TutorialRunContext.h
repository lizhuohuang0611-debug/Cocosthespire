#pragma once

#include <memory>

#include "Common/GameSession.h"
#include "Common/TutorialController.h"

namespace cocosthespire {

// The active scenes share this owner; the ordinary singleton is never swapped out.
struct TutorialRunContext
{
    std::unique_ptr<GameSession> session;
    TutorialController controller;
    bool exiting = false;
};

} // namespace cocosthespire
