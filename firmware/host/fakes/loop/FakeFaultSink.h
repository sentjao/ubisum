#pragma once
#include "core/loop/FaultKind.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"

#include <cstdint>
#include <mutex>
#include <vector>

namespace ubisum::fakes {

// Keeps what was recorded, for the tests to look at. With forwardTo set it
// also passes everything on -- the assembly rig forwards to the real
// FaultRecorder, as app_main wires the loop to it (A2b review, M5).
class FakeFaultSink : public IFaultSink, public IHealthCounters {
public:
    struct Entry { FaultKind kind; uint16_t detail; };
    std::vector<Entry> records;
    mutable std::mutex m;
    uint64_t maxLateUs = 0;
    int      lateNotes = 0;
    IFaultSink*      forwardTo = nullptr;
    IHealthCounters* forwardHealthTo = nullptr;
    void noteGuardLateness(uint64_t lateUs) override
    {
        {
            std::lock_guard<std::mutex> g(m);
            ++lateNotes;
            if (lateUs > maxLateUs)
            {
                maxLateUs = lateUs;
            }
        }
        if (forwardHealthTo)
        {
            forwardHealthTo->noteGuardLateness(lateUs);
        }
    }
    void record(FaultKind kind, uint16_t detail) override {
        keep(kind, detail);
        if (forwardTo)
        {
            forwardTo->record(kind, detail);
        }
    }
    // Only keeps it: for a fault the real record already took.
    void keep(FaultKind kind, uint16_t detail) {
        std::lock_guard<std::mutex> g(m);
        records.push_back({kind, detail});
    }
    int count(FaultKind k) const {
        std::lock_guard<std::mutex> g(m);
        int n = 0; for (auto& e : records) if (e.kind == k) ++n; return n;
    }
    // The detail of the last fault of this kind; 0xFFFF when there is none.
    uint16_t lastDetail(FaultKind k) const {
        std::lock_guard<std::mutex> g(m);
        uint16_t d = 0xFFFF;
        for (auto& e : records)
        {
            if (e.kind == k)
            {
                d = e.detail;
            }
        }
        return d;
    }
    int countContract(ContractViolationKind violation) const {
        std::lock_guard<std::mutex> g(m);
        int n = 0;
        for (auto& e : records)
        {
            if (e.kind == FaultKind::ContractViolation && e.detail == static_cast<uint16_t>(violation))
            {
                ++n;
            }
        }
        return n;
    }
};

} // namespace ubisum::fakes
