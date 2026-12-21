#pragma once

#include <cstdint>

namespace r1::hardware::usb_stats {

// Process-wide counters of what the USB layer actually did. They exist so tests
// can prove a negative: that a foreign device path never reaches
// libusb_open()/libusb_claim_interface(), the calls that detach the kernel
// driver from interface 2 and take it over.
//
// This is inert instrumentation with relaxed atomic increments: it never
// changes a transfer, is never read by application code and is not persisted.
// `openAttempts` is incremented immediately before libusb_open() is attempted,
// `interfacesClaimed` after the interface was successfully claimed.

struct Counters {
    uint64_t openAttempts = 0;
    uint64_t interfacesClaimed = 0;
};

Counters counters();
void resetCounters();

// Called by the transport layer.
void noteOpenAttempt();
void noteInterfaceClaimed();

} // namespace r1::hardware::usb_stats
