"""The invalid replies without commands: tables B and C of the spec, each case a
good reply of the backend's writer with one mutation, signed with the test
cloud key so that it reaches the device's reader past the envelope.

The commands' cases wait for good replies with commands (the backend's slice 4).
"""

from devicecontract import cose, keys, paths

from . import wire
from .cases import case
from .verdicts import Case, DeviceVerdict, ServerVerdict
from .wire import LEN, VARINT, Field

# The reply's fields.
V, DEVICE_ID, BATCH_DIGEST, ACK_BATCH, REFUSED_BATCH, REFUSAL_REASON, SERVER_TIME, FAULT_ACK = 1, 2, 3, 4, 5, 6, 7, 8
DEFERRED_BATCH = 10
# FaultAck's fields.
RECORD_ID, FAULT_IDS = 1, 2

TIME_FLOOR_UNIX_S = 1767225600           # 2026-01-01T00:00:00Z
FAULT_ACK_IDS_MAX = 34


def good(name: str) -> list[Field]:
    """The fields of a good reply's payload, as the backend's writer made it."""
    return wire.parse((paths.SAMPLES / "good" / "reply" / f"{name}.payload.bin").read_bytes())


def signed(payload: bytes) -> bytes:
    cloud = keys.load(keys.TEST_CLOUD)
    return cose.sign_message(cloud.private, cloud.kid, payload)


def fault_ack(record_id: int | None, ids: list[int]) -> Field:
    inner = [] if record_id is None else [Field(RECORD_ID, VARINT, record_id)]
    if ids:
        inner.append(Field(FAULT_IDS, LEN, b"".join(wire.varint(i) for i in ids)))
    return Field(FAULT_ACK, LEN, wire.serialize(inner))


def broken(reason: str, decode: str, fields: list[Field] | None = None, payload: bytes | None = None,
           note: str | None = None) -> Case:
    """Class 3: the reply breaks the contract - nothing applied, not counted toward the backup path; the
    server's check never signs it."""
    return Case(message=signed(wire.serialize(fields) if payload is None else payload), payload_decode=decode,
                device=DeviceVerdict(cls=3, counts_toward_backup=False, counter_reason=reason),
                server=ServerVerdict(pre_sign_check="refuse"), note=note)


def unbound(reason: str, fields: list[Field]) -> Case:
    """Class 2: a sound reply to another batch - nothing applied, counted toward the backup path."""
    return Case(message=signed(wire.serialize(fields)), payload_decode="ok",
                device=DeviceVerdict(cls=2, counts_toward_backup=True, counter_reason=reason),
                server=ServerVerdict(pre_sign_check="refuse"))


def partial(reason: str | None, fields: list[Field], acknowledgement: bool, clock_set: bool) -> Case:
    """Sound, one part left out: the rest applies; the server's check leaves that part out."""
    return Case(message=signed(wire.serialize(fields)), payload_decode="ok",
                device=DeviceVerdict(cls=0, counts_toward_backup=False, counter_reason=reason,
                                     items_deleted=acknowledgement, clock_set=clock_set),
                server=ServerVerdict(pre_sign_check="leave_out"))


# Table B: the probe, the version.

@case("invalid/reply/broken-field-after-v")
def broken_field_after_v():
    # An unknown field 12 whose length runs past the end: the probe walks the whole payload.
    payload = wire.serialize(good("ack-plain")) + bytes([12 << 3 | LEN, 5, 1])
    return broken("BROKEN_FRAME", "fails", payload=payload, note="field 12's length 5 runs past the end")


@case("invalid/reply/v-missing")
def v_missing():
    return broken("VERSION_MISMATCH", "ok", wire.without(good("ack-plain"), V))


@case("invalid/reply/v-2")
def v_2():
    return broken("VERSION_MISMATCH", "ok", wire.replaced(good("ack-plain"), Field(V, VARINT, 2)))


# Table B: the frame.

@case("invalid/reply/device-id-17-bytes")
def device_id_17_bytes():
    fields = good("ack-plain")
    longer = wire.get(fields, DEVICE_ID).value + b"\x00"
    return broken("BROKEN_FRAME", "ok", wire.replaced(fields, Field(DEVICE_ID, LEN, longer)))


@case("invalid/reply/ack-batch-length-delimited")
def ack_batch_length_delimited():
    return broken("BROKEN_FRAME", "ok", wire.replaced(good("ack-plain"), Field(ACK_BATCH, LEN, wire.varint(17))))


@case("invalid/reply/fault-ack-past-the-end")
def fault_ack_past_the_end():
    fields = good("ack-fault-ack")
    if fields[-1].number != FAULT_ACK:
        raise ValueError("ack-fault-ack: fault_ack is expected last")
    payload = wire.serialize(fields)
    length_at = len(payload) - len(fields[-1].value) - 1
    payload = payload[:length_at] + bytes([payload[length_at] + 1]) + payload[length_at + 1:]
    return broken("BROKEN_FRAME", "fails", payload=payload, note="fault_ack's length runs one byte past the end")


# Table B: the header's shape.

@case("invalid/reply/device-id-missing")
def device_id_missing():
    return broken("INVALID_HEADER", "ok", wire.without(good("ack-plain"), DEVICE_ID))


@case("invalid/reply/batch-digest-15-bytes")
def batch_digest_15_bytes():
    fields = good("ack-plain")
    shorter = wire.get(fields, BATCH_DIGEST).value[:15]
    return broken("INVALID_HEADER", "ok", wire.replaced(fields, Field(BATCH_DIGEST, LEN, shorter)))


@case("invalid/reply/neither-ack-nor-refused")
def neither_ack_nor_refused():
    return broken("INVALID_HEADER", "ok", wire.without(good("ack-plain"), ACK_BATCH))


@case("invalid/reply/ack-and-refused")
def ack_and_refused():
    fields = good("ack-plain") + [Field(REFUSED_BATCH, VARINT, 17), Field(REFUSAL_REASON, VARINT, 1)]
    return broken("INVALID_HEADER", "ok", fields)


@case("invalid/reply/refused-without-reason")
def refused_without_reason():
    return broken("INVALID_HEADER", "ok", wire.without(good("refused-unknown-device"), REFUSAL_REASON))


@case("invalid/reply/ack-with-reason")
def ack_with_reason():
    return broken("INVALID_HEADER", "ok", good("ack-plain") + [Field(REFUSAL_REASON, VARINT, 1)])


@case("invalid/reply/deferred-with-ack")
def deferred_with_ack():
    return broken("INVALID_HEADER", "ok", good("ack-plain") + [Field(DEFERRED_BATCH, VARINT, 17)])


# Table B: the binding.

@case("invalid/reply/device-id-other")
def device_id_other():
    fields = good("ack-plain")
    other = bytearray(wire.get(fields, DEVICE_ID).value)
    other[-1] ^= 0x01
    return unbound("DEVICE_ID_MISMATCH", wire.replaced(fields, Field(DEVICE_ID, LEN, bytes(other))))


@case("invalid/reply/batch-other")
def batch_other():
    return unbound("BATCH_MISMATCH", wire.replaced(good("ack-plain"), Field(ACK_BATCH, VARINT, 18)))


@case("invalid/reply/batch-digest-other")
def batch_digest_other():
    fields = good("ack-plain")
    other = bytearray(wire.get(fields, BATCH_DIGEST).value)
    other[0] ^= 0x01
    return unbound("DIGEST_MISMATCH", wire.replaced(fields, Field(BATCH_DIGEST, LEN, bytes(other))))


# Table C: the server's time.

@case("invalid/reply/time-missing")
def time_missing():
    return partial("SERVER_TIME_INVALID", wire.without(good("ack-plain"), SERVER_TIME), True, False)


@case("invalid/reply/time-below-floor")
def time_below_floor():
    fields = wire.replaced(good("ack-plain"), Field(SERVER_TIME, VARINT, TIME_FLOOR_UNIX_S - 1))
    return partial("SERVER_TIME_INVALID", fields, True, False)


@case("invalid/reply/refusal-time-missing")
def refusal_time_missing():
    return partial("SERVER_TIME_INVALID", wire.without(good("refused-server-fault"), SERVER_TIME), False, False)


# Table C: fault_ack.

@case("invalid/reply/fault-ack-record-0")
def fault_ack_record_0():
    return partial("FAULT_ACK_INVALID", wire.replaced(good("ack-fault-ack"), fault_ack(0, [1, 2, 130])), True, True)


@case("invalid/reply/fault-ack-record-missing")
def fault_ack_record_missing():
    return partial("FAULT_ACK_INVALID", wire.replaced(good("ack-fault-ack"), fault_ack(None, [1, 2, 130])), True, True)


@case("invalid/reply/fault-ack-no-ids")
def fault_ack_no_ids():
    return partial("FAULT_ACK_INVALID", wire.replaced(good("ack-fault-ack"), fault_ack(2, [])), True, True)


@case("invalid/reply/fault-ack-id-0")
def fault_ack_id_0():
    return partial("FAULT_ACK_INVALID", wire.replaced(good("ack-fault-ack"), fault_ack(2, [1, 0, 130])), True, True)


@case("invalid/reply/fault-ack-35-ids")
def fault_ack_35_ids():
    ids = list(range(1, FAULT_ACK_IDS_MAX + 2))
    return partial("FAULT_ACK_INVALID", wire.replaced(good("ack-fault-ack"), fault_ack(2, ids)), True, True)


@case("invalid/reply/fault-ack-varint")
def fault_ack_varint():
    fields = wire.replaced(good("ack-fault-ack"), Field(FAULT_ACK, VARINT, 2))
    return partial("FAULT_ACK_INVALID", fields, True, True)


@case("invalid/reply/refusal-with-fault-ack")
def refusal_with_fault_ack():
    # Ignored without a verdict: a refusal's fault_ack is never read.
    return partial(None, good("refused-server-fault") + [fault_ack(2, [1, 2, 130])], False, True)
