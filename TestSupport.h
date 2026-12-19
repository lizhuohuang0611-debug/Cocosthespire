#pragma once

#include <iostream>

namespace cts::test
{

    inline bool check(bool condition,
                      const char *message)
    {
        if (!condition)
        {
            std::cerr << "[FAIL] "
                      << message << '\n';

            return false;
        }

        std::cout << "[PASS] "
                  << message << '\n';

        return true;
    }

}