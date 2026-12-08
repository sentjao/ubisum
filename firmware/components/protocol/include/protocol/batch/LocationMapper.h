#pragma once
#include "protocol.pb.h"
#include "protocol/batch/KnownLocation.h"
#include "protocol/batch/Moment.h"

namespace ubisum::batch {

// A Location from what is known: every observation with its age at the item's
// creation. Of more cells or access points than the list holds, the strongest
// are kept: the tail adds nothing to the cloud's geolocation.
class LocationMapper {
public:
    LocationMapper() = delete;

    // Fills what is known and answers whether anything was: a Location that is
    // present is never empty, so the caller sets its has_ flag from the answer.
    static bool fill(const KnownLocation& known, const Moment& itemCreated, ubisum_device_protocol_v1_Location& location);

private:
    static bool fillCells(const CellScanObservation& scan, const Moment& itemCreated,
                          ubisum_device_protocol_v1_CellScan& cells);
    static bool fillWifi(const WifiScanObservation& scan, const Moment& itemCreated,
                         ubisum_device_protocol_v1_WifiScan& wifi);
};

} // namespace ubisum::batch
