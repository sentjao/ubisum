#pragma once
#include "core/IClock.h"
#include "core/ILog.h"
#include "core/IOutbox.h"
#include "core/IUtcClock.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/IWakeSignal.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/NumberBlock.h"
#include "core/outbox/IOutboxQueue.h"
#include "core/outbox/OutboxRecordData.h"
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ubisum {

// The F1 outbox: a few items in RTC memory that survives every reset but a
// power loss. The machine queues; the sending side selects and the server's
// acknowledgement deletes. A HEARTBEAT is evicted when the record is full; an
// unsent HELLO is replaced by a newer one, never a Binding HELLO; one
// fault-report marker at most. Not thread-safe: the loop's task only.
class F1Outbox : public IOutbox, public IOutboxQueue {
public:
    F1Outbox(OutboxRecordData& record, NumberBlock& seqs, const BootEpoch& epoch, const IClock& clock,
             const IUtcClock& utc, ILog& log)
        : record_(record), seqs_(seqs), epoch_(epoch), clock_(clock), utc_(utc), log_(log)
    {
    }

    // At the start, before the first item: a record that is not valid is
    // emptied.
    void start();

    // IOutbox
    ItemSeq takeSeq() override;
    void enqueue(const OutboxItem& item) override;
    void requestSession() override;
    bool isEmpty() const override { return record_.count == 0; }
    size_t count() const { return record_.count; }

    // IOutboxQueue
    size_t sendOrder(std::span<uint8_t> order) const override;
    const OutboxEntry& entry(size_t index) const override { return record_.entries[index]; }
    ItemSeq renumberMarker() override;
    void acknowledge(std::span<const ItemSeq> seqs) override;
    bool hasHighPriority() const override;
    bool takeSessionRequest() override;

    // The session's task, rung by every request. Before the machine runs.
    void bindSessionBell(IWakeSignal& bell) { sessionBell_ = &bell; }

    // The session's timer, armed due now by every request [C-25]: until the
    // session takes it, its deadline keeps the device from a deep sleep - the
    // session's task may not have started its operation yet when the loop's
    // pass reaches the last check. Before the machine runs.
    void bindSessionTimer(IServiceTimers& timers) { sessionTimers_ = &timers; }

    uint32_t evictedHeartbeats() const { return record_.evictedHeartbeats; }
    uint32_t replacedHellos() const { return record_.replacedHellos; }

private:
    bool isValid() const;
    void seal();
    OutboxEntry entryFor(const OutboxItem& item) const;
    void removeAt(size_t index);
    void append(const OutboxEntry& entry);
    // The index of the HELLO a new non-Binding HELLO replaces, or the capacity.
    size_t helloToReplace() const;
    size_t markerIndex() const;
    bool makeRoom();

    OutboxRecordData& record_;
    NumberBlock&      seqs_;
    const BootEpoch&  epoch_;
    const IClock&     clock_;
    const IUtcClock&  utc_;
    ILog&             log_;
    std::atomic<bool> sessionRequested_{false};
    IWakeSignal*      sessionBell_ = nullptr;
    IServiceTimers*   sessionTimers_ = nullptr;
};

} // namespace ubisum
