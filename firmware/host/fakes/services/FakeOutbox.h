#pragma once
#include "CallJournal.h"
#include "core/IOutbox.h"
#include "core/Outbox.h"
#include "core/Types.h"
#include <vector>

namespace ubisum::fakes {

class FakeOutbox : public IOutbox {
public:
    explicit FakeOutbox(CallJournal& j) : j_(j) {}

    ItemSeq takeSeq() override {
        j_.add("takeSeq()=%u", nextSeq);
        return nextSeq++;
    }
    void enqueue(const OutboxItem& i) override {
        if (i.incidentId != 0)
        {
            j_.add("enqueue(%s #%u) seq=%u", messageName(i.type), i.incidentId, i.seq);
        }
        else
        {
            j_.add("enqueue(%s) seq=%u", messageName(i.type), i.seq);
        }
        items.push_back(i);
    }
    void requestSession() override { j_.add("requestSession()"); ++sessions; }
    bool isEmpty() const override { return !holdsUnsent; }

    // Items wait to be sent: the test says so. `items` keeps every item
    // ever queued, sent or not.
    bool holdsUnsent = false;
    // The number takeSeq() gives next: a test reads a new incident's number
    // ahead -- it is the first number its transition takes.
    ItemSeq nextSeq = 1;

    // The last message of a type, or nullptr.
    const OutboxItem* last(MessageType t) const {
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            if (it->type == t) return &*it;
        return nullptr;
    }
    int countOf(MessageType t) const {
        int n = 0;
        for (const auto& i : items) n += i.type == t ? 1 : 0;
        return n;
    }

    std::vector<OutboxItem> items;
    int sessions = 0;

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
