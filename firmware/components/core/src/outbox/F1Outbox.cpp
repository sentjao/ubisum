#include "core/outbox/F1Outbox.h"
#include "core/loop/Crc32.h"
#include <algorithm>
#include <cstddef>
#include <optional>

namespace ubisum {

namespace {

constexpr const char* kTag = "outbox";

// The two classes the F1 items fall in (the command outcomes, a class above
// both, come with the commands).
enum class Priority : uint8_t { High, Low };

Priority priorityOf(MessageType type)
{
    switch (type) {
        case MessageType::Hello:
        case MessageType::IncidentStart:
        case MessageType::IncidentClosed:
        case MessageType::Tamper:
        case MessageType::OtaReport:
        case MessageType::BatteryDead:
        case MessageType::FaultReport:
            return Priority::High;
        case MessageType::Heartbeat:
            return Priority::Low;
    }
    return Priority::Low;
}

bool isHello(const OutboxEntry& entry) { return entry.item.type == MessageType::Hello; }

bool isBindingHello(const OutboxEntry& entry)
{
    return isHello(entry) && entry.item.helloReason == HelloReason::Binding;
}

size_t crcLength() { return offsetof(OutboxRecordData, crc); }

} // namespace

void F1Outbox::start()
{
    if (isValid())
        return;
    log_.warn(kTag, "record not valid (a power loss or another layout): the outbox starts empty");
    record_ = OutboxRecordData{};
    record_.magic = kOutboxRecordMagic;
    seal();
}

bool F1Outbox::isValid() const
{
    return record_.magic == kOutboxRecordMagic && record_.count <= kOutboxCapacity
           && record_.crc == crc32(&record_, crcLength());
}

void F1Outbox::seal() { record_.crc = crc32(&record_, crcLength()); }

ItemSeq F1Outbox::takeSeq() { return seqs_.take().value_or(0); }

OutboxEntry F1Outbox::entryFor(const OutboxItem& item) const
{
    OutboxEntry entry;
    entry.item         = item;
    entry.createdEpoch = epoch_.value().value_or(0);
    entry.createdUs    = clock_.nowMonotonicUs();
    if (const std::optional<UtcTime> utc = utc_.now())
    {
        entry.hasUtc       = true;
        entry.createdUnixS = utc->unixS;
        entry.syncAgeS     = utc->syncAgeS;
    }
    return entry;
}

void F1Outbox::enqueue(const OutboxItem& item)
{
    const bool isMarker = item.type == MessageType::FaultReport;
    if (isMarker && markerIndex() < record_.count)
        return;   // One marker: its content is built with the batch.
    if (item.seq == 0 && !isMarker)
    {
        log_.error(kTag, "%s without a number not queued", messageName(item.type));
        return;
    }
    const OutboxEntry entry = entryFor(item);
    if (item.type == MessageType::Hello && item.helloReason != HelloReason::Binding)
    {
        const size_t replaced = helloToReplace();
        if (replaced < record_.count)
        {
            removeAt(replaced);
            ++record_.replacedHellos;
            log_.info(kTag, "unsent HELLO replaced (%u so far)", static_cast<unsigned>(record_.replacedHellos));
        }
    }
    if (record_.count == kOutboxCapacity && !makeRoom())
    {
        log_.error(kTag, "full, nothing to evict: %s dropped", messageName(item.type));
        seal();
        return;
    }
    append(entry);
}

size_t F1Outbox::helloToReplace() const
{
    // Only the segment after the last Binding HELLO is touched: below it lies
    // the previous binding.
    size_t from = 0;
    for (size_t i = 0; i < record_.count; ++i)
    {
        if (isBindingHello(record_.entries[i]))
        {
            from = i + 1;
        }
    }
    size_t found = kOutboxCapacity;
    for (size_t i = from; i < record_.count; ++i)
    {
        const OutboxEntry& entry = record_.entries[i];
        if (isHello(entry) && !isBindingHello(entry)
            && (found == kOutboxCapacity || entry.item.seq > record_.entries[found].item.seq))
        {
            found = i;
        }
    }
    return found;
}

size_t F1Outbox::markerIndex() const
{
    for (size_t i = 0; i < record_.count; ++i)
    {
        if (record_.entries[i].item.type == MessageType::FaultReport)
            return i;
    }
    return kOutboxCapacity;
}

bool F1Outbox::makeRoom()
{
    for (size_t i = 0; i < record_.count; ++i)
    {
        if (record_.entries[i].item.type == MessageType::Heartbeat)
        {
            removeAt(i);
            ++record_.evictedHeartbeats;
            log_.warn(kTag, "full: the oldest HEARTBEAT evicted (%u so far)",
                      static_cast<unsigned>(record_.evictedHeartbeats));
            return true;
        }
    }
    return false;
}

void F1Outbox::removeAt(size_t index)
{
    for (size_t i = index + 1; i < record_.count; ++i)
    {
        record_.entries[i - 1] = record_.entries[i];
    }
    --record_.count;
    record_.entries[record_.count] = OutboxEntry{};
}

void F1Outbox::append(const OutboxEntry& entry)
{
    record_.entries[record_.count] = entry;
    ++record_.count;
    seal();
}

// On the loop's task, from the machine: the timer may be armed here (I6).
void F1Outbox::requestSession()
{
    sessionRequested_.store(true);
    if (sessionTimers_ != nullptr)
    {
        sessionTimers_->arm(ServiceTimer::SessionRetry, 0);
    }
    if (sessionBell_ != nullptr)
    {
        sessionBell_->ring();
    }
}

bool F1Outbox::hasHighPriority() const
{
    for (uint32_t i = 0; i < record_.count; ++i)
    {
        if (priorityOf(record_.entries[i].item.type) == Priority::High)
            return true;
    }
    return false;
}

bool F1Outbox::takeSessionRequest() { return sessionRequested_.exchange(false); }

size_t F1Outbox::sendOrder(std::span<uint8_t> order) const
{
    size_t written = 0;
    for (const Priority priority : {Priority::High, Priority::Low})
    {
        for (size_t i = 0; i < record_.count && written < order.size(); ++i)
        {
            if (priorityOf(record_.entries[i].item.type) == priority)
            {
                order[written++] = static_cast<uint8_t>(i);
            }
        }
    }
    return written;
}

ItemSeq F1Outbox::renumberMarker()
{
    const size_t index = markerIndex();
    if (index >= record_.count)
        return 0;
    const ItemSeq seq = takeSeq();
    record_.entries[index].item.seq = seq;
    seal();
    return seq;
}

void F1Outbox::acknowledge(std::span<const ItemSeq> seqs)
{
    size_t i = 0;
    while (i < record_.count)
    {
        const ItemSeq seq = record_.entries[i].item.seq;
        if (seq != 0 && std::find(seqs.begin(), seqs.end(), seq) != seqs.end())
        {
            removeAt(i);
            continue;
        }
        ++i;
    }
    seal();
}

} // namespace ubisum
