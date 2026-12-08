#pragma once
#include "protocol.pb.h"
#include "protocol/batch/ItemSource.h"
#include "protocol/batch/Moment.h"

namespace ubisum::batch {

// One Item from one outbox item: the common header, then the body of its
// type. The writer rule lives here, in one place: every internal special
// value (0 for "none", kKeySeenUnknown, DepletedCause::None, an unknown
// clock) becomes a field left unset, and UNSPECIFIED is never written.
class ItemMapper {
public:
    ItemMapper() = delete;

    // item must be fresh: all zero, byte by byte (nanopb's init_zero clears
    // only the first member of the body union). now is the moment the batch
    // is written.
    // Answers false when the source lacks what the type needs (the status
    // facts of a status report, the content of a fault report): the item is
    // then not written.
    static bool fill(const ItemSource& source, const Moment& now, ubisum_device_protocol_v1_Item& item);

private:
    static void fillHeader(const ItemSource& source, const Moment& now, ubisum_device_protocol_v1_Item& item);
    static bool fillBody(const ItemSource& source, ubisum_device_protocol_v1_Item& item);
    static bool fillHello(const ItemSource& source, ubisum_device_protocol_v1_Hello& hello);
    static void fillIncidentStart(const ItemSource& source, ubisum_device_protocol_v1_IncidentStart& start);
    static void fillIncidentClosed(const ItemSource& source, ubisum_device_protocol_v1_IncidentClosed& closed);
};

} // namespace ubisum::batch
