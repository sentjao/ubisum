"""Writes the generated files byte for byte the same on every machine: LF line
endings, sorted keys, no time and no randomness."""

import json
from pathlib import Path

import cbor2
from google.protobuf import text_format
from google.protobuf.message import DecodeError

from devicecontract.schema import Schema

from .verdicts import Case

V1 = "ubisum.device.protocol.v1"


def write_tree(root: Path, files: dict[str, bytes]) -> None:
    for name, data in files.items():
        target = root / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)


def write_case(root: Path, name: str, case: Case, schema: Schema) -> None:
    """<name>.bin, <name>.txt and <name>.verdict.json."""
    verdict = json.dumps(case.verdict_dict(), indent=2, sort_keys=True, ensure_ascii=True) + "\n"
    write_tree(root, {
        f"{name}.bin": case.message,
        f"{name}.txt": text_form(case.message, message_type(name), schema, case.note).encode("utf-8"),
        f"{name}.verdict.json": verdict.encode("ascii"),
    })


def message_type(name: str) -> str:
    """Batch for the device's messages, Reply for the cloud's - by the sample's folder."""
    parts = name.split("/")
    direction = parts[2] if parts[1] == "envelope" else parts[1]
    if direction == "batch":
        return f"{V1}.Batch"
    if direction in ("reply", "command"):
        return f"{V1}.Reply"
    raise ValueError(f"{name}: invalid/<batch|reply|command>/... or invalid/envelope/<batch|reply>/...")


def text_form(message: bytes, type_name: str, schema: Schema, note: str | None = None) -> str:
    """The envelope in CBOR diagnostic notation, the payload in protobuf text format -
    or a hex dump with the case's note when it does not decode."""
    lines = []
    payload = None
    try:
        decoded = cbor2.loads(message)
        # cbor2 reads an array inside a tag as a tuple.
        if isinstance(decoded, cbor2.CBORTag) and isinstance(decoded.value, tuple) and len(decoded.value) == 4:
            protected, unprotected, payload, signature = decoded.value
            lines.append(f"{decoded.tag}([h'{_hex(protected)}', {_diag(unprotected)}, "
                         f"h'{_hex(payload)}', h'{_hex(signature)}'])")
        else:
            lines.append(_dump("message (not a COSE_Sign1 of four elements)", message))
    except Exception:
        lines.append(_dump("message (not well-formed CBOR)", message))
    if isinstance(payload, bytes):
        lines.append("")
        try:
            parsed = schema.message_class(type_name).FromString(payload)
            lines.append(text_format.MessageToString(parsed, as_utf8=False).rstrip("\n"))
        except DecodeError:
            lines.append(_dump("payload (does not decode)", payload))
    if note:
        lines += ["", f"# {note}"]
    return "\n".join(lines) + "\n"


def _hex(value) -> str:
    return value.hex() if isinstance(value, bytes) else repr(value)


def _diag(value) -> str:
    return "{}" if value == {} else repr(value)


def _dump(title: str, data: bytes) -> str:
    rows = [" ".join(f"{byte:02x}" for byte in data[i:i + 16]) for i in range(0, len(data), 16)]
    return "\n".join([f"# {title}, {len(data)} bytes"] + rows)
