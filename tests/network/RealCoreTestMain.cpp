#include "TestSupport.h"

namespace cts::test
{
bool RunRealCoreIntegrationTests();
bool RunRealCoreAdapterTests();
}

int main()
{
    const bool integration = cts::test::RunRealCoreIntegrationTests();
    const bool adapters = cts::test::RunRealCoreAdapterTests();
    return (integration && adapters) ? 0 : 1;
}
