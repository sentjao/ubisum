"""What each side that reads a sample must do with it - written by a person in the
case method, from the spec's tables; never computed by the code under test.

Dataclasses, so a misspelt or unknown field fails at generation, not in a test
months later. The generator writes them as <name>.verdict.json.
"""

from dataclasses import asdict, dataclass
from dataclasses import field as dataclass_field

PAYLOAD_DECODE = ("ok", "fails", "not_reached")
SERVER_BATCH_VERDICTS = ("accepted", "read_as_not_set", "quarantine", "signed_refusal", "refused_at_entrance",
                         "no_signed_reply")
SERVER_PRE_SIGN = ("refuse", "leave_out", "withdraw")
COMMAND_OUTCOMES = ("skipped", "event", "nack")


def _one_of(name: str, value, allowed) -> None:
    if value is not None and value not in allowed:
        raise ValueError(f"{name} = {value!r}, expected one of {allowed}")


@dataclass(frozen=True)
class CommandVerdict:
    cmd_seq: int
    outcome: str                         # skipped, event, nack
    event: str | None = None             # the machine's event when outcome is "event"
    nack_reason: str | None = None       # when outcome is "nack"
    field: str | None = None             # the field a refusal names

    def __post_init__(self):
        _one_of("outcome", self.outcome, COMMAND_OUTCOMES)


@dataclass(frozen=True)
class DeviceVerdict:
    """The device reading a reply."""
    cls: int                             # 0 = sound; 1, 2, 3 = the class of a failed reply
    counts_toward_backup: bool
    counter_reason: str | None = None    # ReplyFaultReason without its prefix, or None
    items_deleted: bool = False
    clock_set: bool = False
    l_moves: bool = False
    commands: tuple[CommandVerdict, ...] = ()

    def __post_init__(self):
        _one_of("cls", self.cls, (0, 1, 2, 3))


@dataclass(frozen=True)
class ServerVerdict:
    """The server reading a batch (verdict) or checking a reply before signing (pre_sign_check).

    refused_at_entrance: no signed reply, refused before the signature is checked;
    no_signed_reply: no signed reply after the entrance - the refusal probe failed, or a
    verified batch whose top level does not decode. Class 1 for the device either way.
    """
    verdict: str | None = None
    reason: str | None = None            # a signed refusal's BatchRefusalReason without its prefix
    item_seq: int | None = None          # the item read_as_not_set or quarantined
    field: str | None = None             # the path from the batch's root, e.g. items[2].heartbeat.counters[3].counter
    pre_sign_check: str | None = None
    details: dict = dataclass_field(default_factory=dict)

    def __post_init__(self):
        _one_of("verdict", self.verdict, SERVER_BATCH_VERDICTS)
        _one_of("pre_sign_check", self.pre_sign_check, SERVER_PRE_SIGN)
        if (self.verdict is None) == (self.pre_sign_check is None):
            raise ValueError("a server verdict is either a batch verdict or a pre-sign check")


@dataclass(frozen=True)
class Case:
    message: bytes                       # the whole COSE_Sign1 as on the wire
    payload_decode: str                  # what the reference protobuf does with the payload
    device: DeviceVerdict | None = None
    server: ServerVerdict | None = None
    note: str | None = None              # shown in .txt when the payload does not decode

    def __post_init__(self):
        _one_of("payload_decode", self.payload_decode, PAYLOAD_DECODE)
        if self.device is None and self.server is None:
            raise ValueError("a case names the verdict of at least one side")

    def verdict_dict(self) -> dict:
        result = {"payload_decode": self.payload_decode}
        if self.device is not None:
            result["device"] = asdict(self.device)
        if self.server is not None:
            result["server"] = asdict(self.server)
        return result
