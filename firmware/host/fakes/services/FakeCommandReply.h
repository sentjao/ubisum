#pragma once
#include "CallJournal.h"
#include "core/ICommandReply.h"
#include "core/Types.h"
#include <string>

namespace ubisum::fakes {

class FakeCommandReply : public ICommandReply {
public:
    explicit FakeCommandReply(CallJournal& j) : j_(j) {}
    // "ack(seq)" and "nack(seq,reason)" first, so that a test can look for
    // them alone; then what the refusal names, the incident if any, and the
    // outcome's own item number.
    void ack(CmdSeq seq, ItemSeq item, IncidentId incident) override
    {
        j_.add("ack(%u)%s item=%u", seq, incidentText(incident).c_str(), item);
        lastItem = item;
    }
    void nack(CmdSeq seq, ItemSeq item, const CommandRefusal& r, IncidentId incident) override
    {
        lastItem = item;
        std::string invalid;
        if (r.reason == NackReason::InvalidCommand)
        {
            invalid = std::string(" ") + invalidReasonName(r.invalid) + " field " + std::to_string(r.field);
        }
        j_.add("nack(%u,%s)%s%s item=%u", seq, nackReasonName(r.reason), invalid.c_str(),
               incidentText(incident).c_str(), item);
    }

    ItemSeq lastItem = 0;   // The item number of the last outcome.

private:
    static std::string incidentText(IncidentId incident)
    {
        return incident != 0 ? " #" + std::to_string(incident) : std::string();
    }

    CallJournal& j_;
};

} // namespace ubisum::fakes
