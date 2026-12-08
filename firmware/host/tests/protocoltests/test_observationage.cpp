// An observation's age at the item's creation: from the monotonic clock
// inside one epoch, from UTC across epochs, nothing when neither gives a
// valid duration.
#include "protocol/batch/LocationMapper.h"
#include "protocol/batch/ObservationAge.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>

using namespace ubisum::batch;

namespace {

constexpr int64_t kNoon = 1'790'000'000;  // Some time in 2026, above the floor.

Moment at(uint32_t epoch, uint64_t seconds, std::optional<int64_t> utc = std::nullopt)
{
    Moment moment;
    moment.bootEpoch = epoch;
    moment.monotonicUs = seconds * 1'000'000;
    if (utc)
        moment.utc = UtcTime{*utc, 0};
    return moment;
}

} // namespace

// A scan at second 10, the item at second 40: 30, also before the clock of day is set.
TEST(ObservationAge, SameEpochFromTheMonotonicClock)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 10), at(7, 40)), 30u);
}

TEST(ObservationAge, AGenuineZero)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 40), at(7, 40)), 0u);
}

TEST(ObservationAge, AnObservationAfterTheItemHasNoAge)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 41), at(7, 40)), std::nullopt);
}

// The last known position across a chip reset: the clock unknown at the item's creation.
TEST(ObservationAge, EarlierEpochWithTheClockUnknown)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 500, kNoon), at(8, 5)), std::nullopt);
}

// The same after the reply's server time set the clock.
TEST(ObservationAge, EarlierEpochFromUtc)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 500, kNoon), at(8, 5, kNoon + 3600)), 3600u);
}

// The old monotonic tick says nothing across a reset, even when it is larger.
TEST(ObservationAge, EarlierEpochIgnoresTheOldTick)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 9000, kNoon), at(8, 5, kNoon + 60)), 60u);
}

// A scan stamped by a fast clock, then a reset and the server's time: -3 s is no age, never 0.
TEST(ObservationAge, NegativeUtcDifferenceIsNoAge)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 500, kNoon + 3), at(8, 5, kNoon)), std::nullopt);
}

TEST(ObservationAge, ObservationWithoutUtcFromAnEarlierEpoch)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 500), at(8, 5, kNoon)), std::nullopt);
}

TEST(ObservationAge, AboveUint32IsNoAge)
{
    EXPECT_EQ(ObservationAge::seconds(at(7, 0, 0), at(8, 0, int64_t{UINT32_MAX} + 1)), std::nullopt);
    EXPECT_EQ(ObservationAge::seconds(at(7, 0, 0), at(8, 0, int64_t{UINT32_MAX})), UINT32_MAX);
}

TEST(LocationMapper, NothingKnownIsNoLocation)
{
    ubisum_device_protocol_v1_Location location;
    EXPECT_FALSE(LocationMapper::fill(KnownLocation{}, at(7, 40), location));
    EXPECT_FALSE(location.has_gnss || location.has_cells || location.has_wifi);
}

TEST(LocationMapper, GnssWithItsAge)
{
    KnownLocation known;
    known.gnss = GnssObservation{321234567, 348765432, 12, at(7, 10)};
    ubisum_device_protocol_v1_Location location;
    ASSERT_TRUE(LocationMapper::fill(known, at(7, 40), location));
    ASSERT_TRUE(location.has_gnss);
    EXPECT_EQ(location.gnss.latitude_e7, 321234567);
    EXPECT_EQ(location.gnss.longitude_e7, 348765432);
    EXPECT_EQ(location.gnss.accuracy_m, 12u);
    EXPECT_TRUE(location.gnss.has_age_s);
    EXPECT_EQ(location.gnss.age_s, 30u);
    EXPECT_FALSE(location.has_cells);
}

// After a reset with the clock unknown: the fix goes without its age.
TEST(LocationMapper, GnssWithoutAge)
{
    KnownLocation known;
    known.gnss = GnssObservation{1, 2, 3, at(7, 10, kNoon)};
    ubisum_device_protocol_v1_Location location;
    ASSERT_TRUE(LocationMapper::fill(known, at(8, 4), location));
    EXPECT_TRUE(location.has_gnss);
    EXPECT_FALSE(location.gnss.has_age_s);
}

TEST(LocationMapper, AnEmptyScanIsLeftOut)
{
    KnownLocation known;
    known.cells = CellScanObservation{{}, at(7, 10)};
    ubisum_device_protocol_v1_Location location;
    EXPECT_FALSE(LocationMapper::fill(known, at(7, 40), location));
    EXPECT_FALSE(location.has_cells);
}

// Of more cells than the list holds, the strongest by RSRP, the strongest
// first; an unknown RSRP ranks last.
TEST(LocationMapper, TheStrongestCellsAreKept)
{
    std::array<CellObservation, 10> cells{};
    for (size_t index = 0; index < cells.size(); ++index)
    {
        cells[index].cellId = static_cast<uint32_t>(index);
        cells[index].tac = 7;
        cells[index].rsrpDbm = -120 + static_cast<int32_t>(index);  // Cell 9 the strongest.
    }
    cells[9].rsrpDbm.reset();  // Unknown: last.
    cells[0].serving = true;
    std::memcpy(cells[0].plmn, "42501", sizeof("42501"));

    KnownLocation known;
    known.cells = CellScanObservation{cells, at(7, 30)};
    ubisum_device_protocol_v1_Location location;
    ASSERT_TRUE(LocationMapper::fill(known, at(7, 40), location));
    ASSERT_EQ(location.cells.cells_count, 8u);
    for (size_t place = 0; place < 8; ++place)
        EXPECT_EQ(location.cells.cells[place].cell_id, 8 - place) << "place " << place;
    EXPECT_EQ(location.cells.age_s, 10u);
    for (size_t place = 0; place < 8; ++place)
    {
        EXPECT_TRUE(location.cells.cells[place].has_tac);
        EXPECT_TRUE(location.cells.cells[place].has_cell_id);
        EXPECT_TRUE(location.cells.cells[place].has_rsrp_dbm);
        EXPECT_FALSE(location.cells.cells[place].has_serving);
        EXPECT_FALSE(location.cells.cells[place].has_plmn);
    }
}

TEST(LocationMapper, CellFieldsAsKnown)
{
    std::array<CellObservation, 1> cells{};
    std::memcpy(cells[0].plmn, "42501", sizeof("42501"));
    cells[0].tac = 4;
    cells[0].cellId = 0x0ABCDEF;
    cells[0].serving = true;
    KnownLocation known;
    known.cells = CellScanObservation{cells, at(7, 30)};
    ubisum_device_protocol_v1_Location location;
    ASSERT_TRUE(LocationMapper::fill(known, at(7, 40), location));
    const auto& cell = location.cells.cells[0];
    EXPECT_TRUE(cell.has_plmn);
    EXPECT_STREQ(cell.plmn, "42501");
    EXPECT_EQ(cell.cell_id, 0x0ABCDEFu);
    EXPECT_FALSE(cell.has_rsrp_dbm);
    EXPECT_TRUE(cell.has_serving);
    EXPECT_TRUE(cell.serving);
}

TEST(LocationMapper, TheStrongestAccessPointsAreKept)
{
    std::array<WifiApObservation, 14> aps{};
    for (size_t index = 0; index < aps.size(); ++index)
    {
        aps[index].bssid = {0, 0, 0, 0, 0, static_cast<uint8_t>(index)};
        aps[index].rssiDbm = -90 + static_cast<int32_t>(index);
    }
    KnownLocation known;
    known.wifi = WifiScanObservation{aps, at(7, 40)};
    ubisum_device_protocol_v1_Location location;
    ASSERT_TRUE(LocationMapper::fill(known, at(7, 40), location));
    ASSERT_EQ(location.wifi.access_points_count, 12u);
    EXPECT_EQ(location.wifi.access_points[0].bssid.bytes[5], 13);
    EXPECT_EQ(location.wifi.access_points[11].bssid.bytes[5], 2);
    EXPECT_EQ(location.wifi.access_points[0].bssid.size, 6u);
    EXPECT_TRUE(location.wifi.has_age_s);
    EXPECT_EQ(location.wifi.age_s, 0u);
}
