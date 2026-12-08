#include "protocol/batch/LocationMapper.h"
#include "protocol/batch/ObservationAge.h"
#include "protocol/batch/TextField.h"
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <span>

namespace ubisum::batch {

namespace {

// A signal strength for ordering: an unknown one ranks below every known one.
int64_t strength(const std::optional<int32_t>& dbm)
{
    return dbm ? *dbm : std::numeric_limits<int64_t>::min();
}

// The indices of the strongest entries, at most N, the strongest first; equal
// strengths keep their order. Answers how many were chosen.
template <size_t N, typename Entry, typename Strength>
size_t strongest(std::span<const Entry> entries, Strength strengthOf, std::array<size_t, N>& chosen)
{
    size_t count = 0;
    for (size_t index = 0; index < entries.size(); ++index)
    {
        const int64_t value = strengthOf(entries[index]);
        // The place the entry takes among those chosen so far.
        size_t place = count;
        while (place > 0 && strengthOf(entries[chosen[place - 1]]) < value)
            --place;
        if (place == N)
            continue;
        const size_t last = count < N ? count : N - 1;
        for (size_t moved = last; moved > place; --moved)
            chosen[moved] = chosen[moved - 1];
        chosen[place] = index;
        if (count < N)
            ++count;
    }
    return count;
}

} // namespace

bool LocationMapper::fill(const KnownLocation& known, const Moment& itemCreated, ubisum_device_protocol_v1_Location& location)
{
    location = ubisum_device_protocol_v1_Location_init_zero;
    if (known.gnss)
    {
        location.has_gnss = true;
        location.gnss.has_latitude_e7 = true;
        location.gnss.latitude_e7 = known.gnss->latitudeE7;
        location.gnss.has_longitude_e7 = true;
        location.gnss.longitude_e7 = known.gnss->longitudeE7;
        location.gnss.has_accuracy_m = true;
        location.gnss.accuracy_m = known.gnss->accuracyM;
        const auto age = ObservationAge::seconds(known.gnss->observed, itemCreated);
        location.gnss.has_age_s = age.has_value();
        location.gnss.age_s = age.value_or(0);
    }
    if (known.cells)
        location.has_cells = fillCells(*known.cells, itemCreated, location.cells);
    if (known.wifi)
        location.has_wifi = fillWifi(*known.wifi, itemCreated, location.wifi);
    return location.has_gnss || location.has_cells || location.has_wifi;
}

bool LocationMapper::fillCells(const CellScanObservation& scan, const Moment& itemCreated,
                               ubisum_device_protocol_v1_CellScan& cells)
{
    constexpr size_t kBound = pb_arraysize(ubisum_device_protocol_v1_CellScan, cells);
    std::array<size_t, kBound> chosen{};
    const size_t count = strongest<kBound>(scan.cells, [](const CellObservation& cell) { return strength(cell.rsrpDbm); }, chosen);
    if (count == 0)
        return false;

    for (size_t place = 0; place < count; ++place)
    {
        const CellObservation& from = scan.cells[chosen[place]];
        ubisum_device_protocol_v1_Cell& to = cells.cells[place];
        to = ubisum_device_protocol_v1_Cell_init_zero;
        to.has_plmn = TextField::copy(from.plmn, to.plmn);
        to.has_tac = true;
        to.tac = from.tac;
        to.has_cell_id = true;
        to.cell_id = from.cellId;
        to.has_rsrp_dbm = from.rsrpDbm.has_value();
        to.rsrp_dbm = from.rsrpDbm.value_or(0);
        to.has_serving = from.serving.has_value();
        to.serving = from.serving.value_or(false);
    }
    cells.cells_count = static_cast<pb_size_t>(count);
    const auto age = ObservationAge::seconds(scan.observed, itemCreated);
    cells.has_age_s = age.has_value();
    cells.age_s = age.value_or(0);
    return true;
}

bool LocationMapper::fillWifi(const WifiScanObservation& scan, const Moment& itemCreated,
                              ubisum_device_protocol_v1_WifiScan& wifi)
{
    constexpr size_t kBound = pb_arraysize(ubisum_device_protocol_v1_WifiScan, access_points);
    std::array<size_t, kBound> chosen{};
    const size_t count = strongest<kBound>(scan.accessPoints, [](const WifiApObservation& ap) { return strength(ap.rssiDbm); }, chosen);
    if (count == 0)
        return false;

    for (size_t place = 0; place < count; ++place)
    {
        const WifiApObservation& from = scan.accessPoints[chosen[place]];
        ubisum_device_protocol_v1_WifiAp& to = wifi.access_points[place];
        to = ubisum_device_protocol_v1_WifiAp_init_zero;
        to.has_bssid = true;
        to.bssid.size = static_cast<pb_size_t>(from.bssid.size());
        std::memcpy(to.bssid.bytes, from.bssid.data(), from.bssid.size());
        to.has_rssi_dbm = from.rssiDbm.has_value();
        to.rssi_dbm = from.rssiDbm.value_or(0);
    }
    wifi.access_points_count = static_cast<pb_size_t>(count);
    const auto age = ObservationAge::seconds(scan.observed, itemCreated);
    wifi.has_age_s = age.has_value();
    wifi.age_s = age.value_or(0);
    return true;
}

} // namespace ubisum::batch
