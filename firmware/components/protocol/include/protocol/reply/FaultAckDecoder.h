#pragma once
#include "protocol.pb.h"
#include "protocol/reply/PayloadWindow.h"
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::reply {

// Decodes the reply's fault_ack on its own, in its callback. Every occurrence
// of the field is merged into the one FaultAck, as protobuf merges a singular
// message field (a scalar: the last value wins; a list: appended). A piece
// that does not decode, a piece outside the payload (the wrong wire type), or
// more ids than the list holds marks it malformed: a partial fault of the
// reply, never a broken frame. Each piece is decoded on a copy of the
// callback's stream, and the callback's own stream is always read to the end
// of the piece, so the walk of the reply goes on whatever the decode did.
// Once malformed, later pieces are skipped undecoded.
class FaultAckDecoder {
public:
    enum class State : uint8_t {
        Absent,    // no occurrence
        Sound,     // record_id set and not 0, at least one id, no id 0
        Malformed, // anything else
    };

    // Once per reply, before its walk: the merged value and the flag start fresh.
    void reset(std::span<const uint8_t> payload);

    // Hooks the decoder into the reply's fault_ack field.
    void attach(ubisum_device_protocol_v1_Reply& reply);

    State state() const;

    // The merged acknowledgement; only when the state is Sound.
    const ubisum_device_protocol_v1_FaultAck& value() const { return faultAck_; }

private:
    static bool decodePiece(pb_istream_t* stream, const pb_field_t* field, void** arg);
    void piece(pb_istream_t& stream);

    std::optional<PayloadWindow>      window_;
    ubisum_device_protocol_v1_FaultAck faultAck_ = ubisum_device_protocol_v1_FaultAck_init_zero;
    bool                              seen_      = false;
    bool                              malformed_ = false;
};

} // namespace ubisum::reply
