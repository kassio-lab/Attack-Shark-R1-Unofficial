#pragma once

#include <cstdlib>

namespace r1::hardware {

// Test-only process-wide lockdown. The default CTest suite sets
// R1_TEST_DISABLE_HARDWARE=1 so even a forgotten injection seam cannot reach a
// real input node, libusb handle or USB endpoint. Production code never sets
// this variable; an unset or "0" value leaves the real backends untouched.
inline bool hardwareDisabledForTests()
{
    const char *value = std::getenv("R1_TEST_DISABLE_HARDWARE");
    return value != nullptr && value[0] != '\0' && value[0] != '0';
}

} // namespace r1::hardware
