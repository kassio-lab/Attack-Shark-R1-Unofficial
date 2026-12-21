#include "hardware/usb_access_stats.h"

#include <atomic>

namespace r1::hardware::usb_stats {

namespace {

std::atomic<uint64_t> &openAttemptsCounter()
{
    static std::atomic<uint64_t> value{0};
    return value;
}

std::atomic<uint64_t> &interfacesClaimedCounter()
{
    static std::atomic<uint64_t> value{0};
    return value;
}

} // namespace

Counters counters()
{
    Counters snapshot;
    snapshot.openAttempts = openAttemptsCounter().load(std::memory_order_relaxed);
    snapshot.interfacesClaimed =
        interfacesClaimedCounter().load(std::memory_order_relaxed);
    return snapshot;
}

void resetCounters()
{
    openAttemptsCounter().store(0, std::memory_order_relaxed);
    interfacesClaimedCounter().store(0, std::memory_order_relaxed);
}

void noteOpenAttempt()
{
    openAttemptsCounter().fetch_add(1, std::memory_order_relaxed);
}

void noteInterfaceClaimed()
{
    interfacesClaimedCounter().fetch_add(1, std::memory_order_relaxed);
}

} // namespace r1::hardware::usb_stats
