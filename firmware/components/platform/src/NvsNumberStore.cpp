#include "platform/NvsNumberStore.h"
#include "NvsRecordIo.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";

const char* keyOf(NumberKind kind)
{
    switch (kind) {
        case NumberKind::SeqIssuedUpTo:
            return "seq_upto";
        case NumberKind::BatchIdIssuedUpTo:
            return "batch_upto";
        case NumberKind::BootEpoch:
            return "boot_epoch";
    }
    return "?";
}

} // namespace

LoadOutcome NvsNumberStore::load(NumberKind kind, uint32_t& value)
{
    uint32_t       stored  = 0;
    esp_err_t      code    = ESP_OK;
    const LoadOutcome outcome = readRecord(nvsStatus_, keyOf(kind), stored, code, log_);
    switch (outcome) {
        case LoadOutcome::Found:
            value = stored;
            break;
        case LoadOutcome::Absent:
            break;
        case LoadOutcome::Failed:
            log_.error(kTag, "%s: read failed: %s", keyOf(kind), esp_err_to_name(code));
            break;
    }
    return outcome;
}

bool NvsNumberStore::save(NumberKind kind, uint32_t value)
{
    const esp_err_t err = writeRecord(nvsStatus_, keyOf(kind), value);
    if (err == ESP_OK)
        return true;
    log_.error(kTag, "%s: write failed: %s", keyOf(kind), esp_err_to_name(err));
    return false;
}

} // namespace ubisum
