#include "TestSupport.h"

namespace cts::test {
bool RunRealCoreIntegrationTests();
bool RunRealCoreAdapterTests();
bool RunRealCoreDiscoveryTests();
}  // namespace cts::test

int main() {
  const bool integration = cts::test::RunRealCoreIntegrationTests();
  const bool adapters = cts::test::RunRealCoreAdapterTests();
  const bool discovery = cts::test::RunRealCoreDiscoveryTests();
  return (integration && adapters && discovery) ? 0 : 1;
}
