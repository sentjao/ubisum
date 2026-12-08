#pragma once
#include "protocol/batch/Moment.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::batch {

// What the device observed of its position: up to one observation of each
// kind, each with the moment it was made. Observations, not conclusions:
// only GNSS gives a coordinate; the cloud locates the cells and access points.

struct GnssObservation {
    int32_t  latitudeE7  = 0;  // Degrees x 10^7.
    int32_t  longitudeE7 = 0;
    uint32_t accuracyM   = 0;  // The horizontal radius.
    Moment   observed;         // Its UTC from the satellites, even while the device's clock is unknown.
};

struct CellObservation {
    char                   plmn[7] = {};  // MCC + MNC as text, e.g. "42501"; empty when unknown.
    uint32_t               tac     = 0;
    uint32_t               cellId  = 0;
    std::optional<int32_t> rsrpDbm;
    std::optional<bool>    serving;
};

struct WifiApObservation {
    std::array<uint8_t, 6> bssid = {};
    std::optional<int32_t> rssiDbm;
};

struct CellScanObservation {
    std::span<const CellObservation> cells;
    Moment                           observed;
};

struct WifiScanObservation {
    std::span<const WifiApObservation> accessPoints;
    Moment                             observed;
};

// The lists are the caller's: they must outlive the writing of the item.
struct KnownLocation {
    std::optional<GnssObservation>     gnss;
    std::optional<CellScanObservation> cells;
    std::optional<WifiScanObservation> wifi;
};

} // namespace ubisum::batch
