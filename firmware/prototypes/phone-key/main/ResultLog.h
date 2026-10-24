#pragma once
#include <cstddef>
#include <cstdint>

#include "KeyCheck.h"

namespace phonekey {

// One check of the autonomous run, as stored in flash. 16 bytes.
// Times are milliseconds from the start of advertising; kNoTime = did not happen.
struct LogRecord {
    static constexpr uint16_t kNoTime = 0xFFFF;
    static constexpr uint8_t  kKeyOk      = 0x01;
    static constexpr uint8_t  kNotStarted = 0x02;  // BLE was busy or not ready

    uint16_t index;      // number of the check in the run, from 0
    uint8_t  boot;       // boot number (low byte) when the check ran
    uint8_t  flags;      // kKeyOk, kNotStarted
    uint32_t uptimeS;    // seconds since that boot, at the start of the check
    uint16_t connectMs;
    uint16_t encryptMs;
    uint16_t nonceMs;
    uint16_t keyOkMs;
};
static_assert(sizeof(LogRecord) == 16);

// Parameters of the autonomous run, kept in NVS so the run survives a reset.
struct RunState {
    bool     active;
    uint16_t count;      // checks in the run
    uint16_t periodS;    // pause between checks
    uint16_t next;       // index of the next check
};

// Results of the autonomous run: an append-only log in the "results" flash
// partition. A record is written once, never rewritten; "clear" erases all.
namespace ResultLog {

bool init();                     // find the partition and the first free slot

size_t capacity();
size_t size();                   // records written

bool append(const LogRecord& r);
bool read(size_t i, LogRecord& out);
bool clear();                    // erase the whole partition

LogRecord fromResult(const CheckResult& r, uint16_t index, uint8_t boot, uint32_t uptimeS);

// Boot counter in NVS, incremented once per start-up.
uint32_t nextBoot();

bool loadRun(RunState& out);
bool saveRun(const RunState& s);

} // namespace ResultLog
} // namespace phonekey
