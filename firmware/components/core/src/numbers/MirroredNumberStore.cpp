#include "core/numbers/MirroredNumberStore.h"
#include "core/loop/Crc32.h"
#include <algorithm>
#include <cstddef>

namespace ubisum {

namespace {

constexpr const char* kTag = "numbers";

constexpr size_t kKinds = sizeof(NumberMirrorData::values) / sizeof(NumberMirrorData::values[0]);
static_assert(static_cast<size_t>(NumberKind::BootEpoch) < kKinds, "a copy for every kind");

size_t crcLength() { return offsetof(NumberMirrorData, crc); }

size_t indexOf(NumberKind kind) { return static_cast<size_t>(kind); }

} // namespace

MirroredNumberStore::MirroredNumberStore(INumberStore& store, NumberMirrorData& mirror, ILog& log)
    : store_(store), mirror_(mirror), log_(log)
{
}

void MirroredNumberStore::start()
{
    if (isValid())
        return;
    log_.warn(kTag, "no valid copy of the numbers (a power loss or another layout)");
    mirror_ = NumberMirrorData{};
    mirror_.magic = kNumberMirrorMagic;
    seal();
}

LoadOutcome MirroredNumberStore::load(NumberKind kind, uint32_t& value)
{
    const uint32_t copy = isValid() ? mirror_.values[indexOf(kind)] : 0;
    uint32_t       stored = 0;
    const LoadOutcome outcome = store_.load(kind, stored);
    switch (outcome) {
        case LoadOutcome::Found:
            value = std::max(stored, copy);
            return LoadOutcome::Found;
        case LoadOutcome::Absent:
            if (copy == 0)
                return LoadOutcome::Absent;
            value = copy;
            return LoadOutcome::Found;
        case LoadOutcome::Failed:
            failedKinds_ = static_cast<uint8_t>(failedKinds_ | (1u << indexOf(kind)));
            if (copy == 0)
                return LoadOutcome::Failed;
            log_.warn(kTag, "kind %u unreadable: going on from the copy, %u", static_cast<unsigned>(indexOf(kind)),
                      static_cast<unsigned>(copy));
            value = copy;
            return LoadOutcome::Found;
    }
    return outcome;
}

bool MirroredNumberStore::save(NumberKind kind, uint32_t value)
{
    if (isValid())
    {
        uint32_t& copy = mirror_.values[indexOf(kind)];
        copy = std::max(copy, value);
        seal();
    }
    return store_.save(kind, value);
}

void MirroredNumberStore::reportFailures(IFaultSink& faults)
{
    for (size_t i = 0; i < kKinds; ++i)
    {
        if ((failedKinds_ & (1u << i)) != 0)
        {
            faults.record(FaultKind::StorageReadFailed, 0);
        }
    }
    failedKinds_ = 0;
}

bool MirroredNumberStore::isValid() const
{
    return mirror_.magic == kNumberMirrorMagic && mirror_.crc == crc32(&mirror_, crcLength());
}

void MirroredNumberStore::seal() { mirror_.crc = crc32(&mirror_, crcLength()); }

} // namespace ubisum
