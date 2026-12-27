#include "TestSupport.h"

namespace cts::test {
bool RunRoomStateMachineTests();
bool RunBattleSyncTrackerTests();
bool RunSessionIntegrationTests();
bool RunDiscoveryTests();
}  // namespace cts::test

int main() {
  const bool room = cts::test::RunRoomStateMachineTests();
  const bool sync = cts::test::RunBattleSyncTrackerTests();
  const bool sessions = cts::test::RunSessionIntegrationTests();
  const bool discovery = cts::test::RunDiscoveryTests();
  return (room && sync && sessions && discovery) ? 0 : 1;
}
