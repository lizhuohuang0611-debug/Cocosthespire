#include "TestSupport.h"

namespace cts::test
{
bool RunRoomStateMachineTests();
bool RunBattleSyncTrackerTests();
bool RunSessionIntegrationTests();
}

int main()
{
    const bool room = cts::test::RunRoomStateMachineTests();
    const bool sync = cts::test::RunBattleSyncTrackerTests();
    const bool sessions = cts::test::RunSessionIntegrationTests();
    return (room && sync && sessions) ? 0 : 1;
}
