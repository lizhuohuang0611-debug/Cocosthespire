#include "TestSupport.h"

namespace cts::test {
bool RunProtocolCodecTests();
bool RunDiscoveryCodecTests();
}  // namespace cts::test

int main() {
  const bool codec = cts::test::RunProtocolCodecTests();
  const bool discovery = cts::test::RunDiscoveryCodecTests();
  return (codec && discovery) ? 0 : 1;
}
