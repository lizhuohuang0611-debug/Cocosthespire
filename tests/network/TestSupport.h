#ifndef COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_
#define COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_

#include <iostream>
#include <string>

namespace cts::test
{

inline int& NetworkFailureCount()
{
    static int count = 0;
    return count;
}

inline void Check(bool condition, const std::string& label)
{
    if (condition)
    {
        std::cout << "[PASS] " << label << std::endl;
    }
    else
    {
        ++NetworkFailureCount();
        std::cout << "[FAIL] " << label << std::endl;
    }
}

inline bool FinishSuite(const char* suite)
{
    const int failures = NetworkFailureCount();
    std::cout << "[" << suite << "] failures: " << failures << std::endl;
    return failures == 0;
}

} // namespace cts::test

#endif // COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_
