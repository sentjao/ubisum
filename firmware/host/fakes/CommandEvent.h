#pragma once
#include "core/Event.h"

namespace ubisum {

// A command as the command processor hands it over, for tests that only name
// its type. A close command names the incident the machine is in (as the app
// would, from the last INCIDENT_START); a refusal is UnknownCommand.
inline Event commandEvent(EventType type, CmdSeq seq, IncidentId current)
{
    if (type == EventType::CmdCloseIncident)
        return Event::createCloseIncident(seq, current);
    if (type == EventType::CmdCloseStolen)
        return Event::createCloseStolen(seq, current);
    if (type == EventType::CmdRefused)
        return Event::createRefused(seq, CommandRefusal{NackReason::UnknownCommand, InvalidReason::Undecodable, 0});
    return Event::createCommand(type, seq);
}

} // namespace ubisum
