#include "Battle/Actions/ActionContext.h"

#include <stdexcept>
#include <utility>

namespace cts::battle
{

  ActionContext::ActionContext(
      BattleState &state, std::vector<std::unique_ptr<GameAction>> &follow_ups)
      : state_(state), follow_ups_(follow_ups) {}

  BattleState &ActionContext::state() { return state_; }

  void ActionContext::scheduleFollowUp(std::unique_ptr<GameAction> action)
  {
    if (!action)
    {
      throw std::invalid_argument("Cannot schedule a null action");
    }
    follow_ups_.push_back(std::move(action));
  }

} // namespace cts::battle
