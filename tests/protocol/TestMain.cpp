#include "TestSupport.h"

namespace cts::test
{
bool RunProtocolCodecTests();
bool RunDiscoveryCodecTests();
}

int main()
{
    const bool codec = cts::test::RunProtocolCodecTests();
    const bool discovery = cts::test::RunDiscoveryCodecTests();
    return (codec && discovery) ? 0 : 1;
}
