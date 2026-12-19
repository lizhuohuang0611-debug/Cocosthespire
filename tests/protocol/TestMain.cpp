#include "TestSupport.h"

namespace cts::test
{
bool RunProtocolCodecTests();
}

int main()
{
    const bool codec = cts::test::RunProtocolCodecTests();
    return codec ? 0 : 1;
}
