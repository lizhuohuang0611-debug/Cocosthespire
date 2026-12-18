#pragma once

#include <iostream>
#include <string>

namespace cts::test
{

inline bool Check(bool condition, const std::string& message)
{
    if (!condition)
    {
        std::cerr << "[FAIL] " << message << '\n';
        return false;
    }
    std::cout << "[PASS] " << message << '\n';
    return true;
}

} // namespace cts::test
