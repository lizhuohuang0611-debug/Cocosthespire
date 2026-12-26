#include "Network/ReconnectCredential.h"

#include <array>
#include <cstdint>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#else
#include <random>
#endif

namespace cts::network
{

namespace
{

char HexDigit(std::uint8_t value)
{
    return value < 10 ? static_cast<char>('0' + value) : static_cast<char>('a' + (value - 10));
}

bool RandomBytes(std::uint8_t* out, std::size_t size)
{
#if defined(_WIN32)
    return BCryptGenRandom(nullptr, out, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    std::random_device device;
    for (std::size_t i = 0; i < size; ++i)
    {
        out[i] = static_cast<std::uint8_t>(device() & 0xFFu);
    }
    return true;
#endif
}

} // namespace

std::string GenerateReconnectCredential()
{
    std::array<std::uint8_t, kReconnectCredentialBytes> bytes{};
    if (!RandomBytes(bytes.data(), bytes.size()))
    {
        return {};
    }
    std::string text;
    text.reserve(kReconnectCredentialHexBytes);
    for (const std::uint8_t byte : bytes)
    {
        text.push_back(HexDigit(static_cast<std::uint8_t>(byte >> 4)));
        text.push_back(HexDigit(static_cast<std::uint8_t>(byte & 0x0Fu)));
    }
    return text;
}

bool IsValidReconnectCredential(const std::string& credential)
{
    if (credential.size() != kReconnectCredentialHexBytes)
    {
        return false;
    }
    for (const char ch : credential)
    {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')))
        {
            return false;
        }
    }
    return true;
}

bool CredentialsEqual(const std::string& left, const std::string& right)
{
    if (left.empty() || left.size() != right.size())
    {
        return false;
    }
    std::uint8_t difference = 0;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        difference = static_cast<std::uint8_t>(
            difference | static_cast<std::uint8_t>(left[i] ^ right[i]));
    }
    return difference == 0;
}

} // namespace cts::network
