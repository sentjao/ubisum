#pragma once
#include "core/Diagnostics.h"
#include "core/ResetReason.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::batch {

// What a status report says beyond the machine's position, taken when the
// item is created. Every value the device does not know is left empty: the
// writer then leaves its field unset, never a made-up value.

// The image's own identity; the texts are the image's constants.
struct DeviceIdentity {
    const char*             model     = nullptr;  // e.g. "UB-BIKE-1"
    const char*             hwRev     = nullptr;  // e.g. "lilygo-t-sim7080g"
    const char*             fwVersion = nullptr;  // e.g. "0.9.6+b231"
    std::optional<uint32_t> configSchema;         // The configuration .proto revision this image reads.
};

struct BatteryFacts {
    std::optional<uint32_t> restMv;
    std::optional<uint32_t> minLoadMv;       // The minimum under load.
    std::optional<uint32_t> brownoutResets;  // The brownout series counter.
    std::optional<int32_t>  temperatureC;
    std::optional<bool>     externalPower;
    std::optional<bool>     chargePausedHot;
};

struct RadioFacts {
    std::optional<int32_t> rssiDbm;
    char                   plmn[7] = {};  // MCC + MNC as text; empty when unknown.
};

struct OutboxFacts {
    uint32_t                depth              = 0;  // Items not yet acknowledged.
    std::optional<uint32_t> heartbeatsEvicted;       // Cumulative; unset until the outbox keeps it for life (FW-47).
    uint32_t                trackPointsThinned = 0;  // The current incident; written in INCIDENT only.
    std::optional<uint32_t> recordsDroppedLastResort;
};

struct StatusFacts {
    DeviceIdentity identity;
    BatteryFacts   battery;
    RadioFacts     radio;
    OutboxFacts    outbox;
    uint32_t       wakeMask = 0;  // WakeReason bits: what woke the chip this time.
    // Every counter this image measures, by Counter; empty when not read.
    std::optional<std::array<uint32_t, kCounterCount>> counters;
    std::optional<uint32_t> gnssLastFixAgeS;  // None since the last chip reset: empty.
    // HELLO SafeMode only: the crash guard's last crash reasons, the latest first.
    std::span<const ResetReason> lastCrashReasons;
};

} // namespace ubisum::batch
