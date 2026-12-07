#include "Core/CoreSmoke.h"
#include "TestSupport.h"

int main()
{
    const int result =
        cts::battle::coreBuildProbe();

    const bool passed =
        cts::test::check(
            result == 42,
            "Core library linked successfully");

    return passed ? 0 : 1;
}