"""The contract checks, run first in the commit order (and later by CI).

    python tools/check.py

 1  buf lint (STANDARD, with the version probe's one exception)
 2  buf breaking (FILE) against the last commit
 3  the size bounds against every release tag fw/*
 4  the descriptor rules
 5  the nanopb options and code = regenerated
 6  the vectors, the invalid samples and the signed good replies = regenerated
 7  every field of the reply set in at least one good reply
 8  every sample's payload decodes - or fails - as its verdict says

Each failure names the file and the rule.
"""

import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import cbor2  # noqa: E402
from google.protobuf import descriptor_pb2  # noqa: E402
from google.protobuf.message import DecodeError  # noqa: E402

import gen_nanopb  # noqa: E402
from devicecontract import buf, cose, paths  # noqa: E402
from devicecontract.schema import Schema, messages  # noqa: E402

FieldProto = descriptor_pb2.FieldDescriptorProto
V1 = "ubisum.device.protocol.v1"

# Field 1 "v" in every top-level message of every protocol package.
TOP_LEVEL = ("ubisum.device.protocol.VersionProbe", f"{V1}.Batch", f"{V1}.Reply")
# Fields that keep their number and type in every version, for ever.
# The reply's fields 1-7: a refusal of a version the server does not know is written
# with these numbers; the batch's field 4: the server's refusal probe reads it unverified.
FIXED_FOR_EVER = (
    (f"{V1}.Reply", 2, "device_id", FieldProto.TYPE_BYTES, ""),
    (f"{V1}.Reply", 3, "batch_digest", FieldProto.TYPE_BYTES, ""),
    (f"{V1}.Reply", 4, "ack_batch", FieldProto.TYPE_UINT32, ""),
    (f"{V1}.Reply", 5, "refused_batch", FieldProto.TYPE_UINT32, ""),
    (f"{V1}.Reply", 6, "refusal_reason", FieldProto.TYPE_ENUM, f".{V1}.BatchRefusalReason"),
    (f"{V1}.Reply", 7, "server_time_unix_s", FieldProto.TYPE_INT64, ""),
    (f"{V1}.Batch", 4, "batch_id", FieldProto.TYPE_UINT32, ""),
)
# FaultAck acknowledges every row of a fault report plus the accumulators' and the degraded set's ids.
FAULT_ACK_IDS = f"{V1}.FaultAck.fault_ids"
FAULT_REPORT_ROWS = f"{V1}.FaultReport.rows"
FAULT_ACK_EXTRA_IDS = 2
# Set in no good reply yet: the commands come with the backend's command queue (its slice 4).
NOT_SET_YET = (f"{V1}.Reply.commands",)


def check_lint(_schema) -> list[str]:
    result = buf.run(["lint"], check=False)
    return [] if result.returncode == 0 else (result.stdout + result.stderr).strip().splitlines()


def check_breaking(_schema) -> list[str]:
    known = subprocess.run(["git", "cat-file", "-e", "HEAD:contracts/device/buf.yaml"],
                           cwd=paths.REPO, capture_output=True)
    if known.returncode != 0:
        print("    (no contract in the last commit: nothing to compare)")
        return []
    against = (paths.REPO / ".git").as_posix() + "#ref=HEAD,subdir=contracts/device"
    result = buf.run(["breaking", "--against", against], check=False)
    return [] if result.returncode == 0 else (result.stdout + result.stderr).strip().splitlines()


def check_release_bounds(schema) -> list[str]:
    tags = subprocess.run(["git", "tag", "--list", "fw/*"], cwd=paths.REPO,
                          capture_output=True, text=True, check=True).stdout.split()
    if not tags:
        print("    (no release tag fw/* yet: the bounds are frozen from the pilot's first image)")
        return []
    current = {bound.path + "." + bound.rule: bound.value for bound in schema.bounds()}
    problems = []
    for tag in tags:
        source = (paths.REPO / ".git").as_posix() + f"#tag={tag},subdir=contracts/device"
        released = Schema(buf.build(source))
        for bound in released.bounds():
            key = bound.path + "." + bound.rule
            if key in current and current[key] != bound.value:
                problems.append(f"{bound.path}: {bound.kind}.{bound.rule} {bound.value} in {tag}, "
                                f"{current[key]} now - a new field or a new version")
    return problems


def check_descriptor(schema) -> list[str]:
    problems = []
    fields = {}
    bounded = {bound.path for bound in schema.bounds()}
    for file in schema.own_files():
        for message, parent in messages(file):
            full = f"{parent}.{message.name}"
            for field in message.field:
                fields[(full, field.number)] = field
                path = f"{full}.{field.name}"
                is_repeated = field.label == FieldProto.LABEL_REPEATED
                in_real_oneof = field.HasField("oneof_index") and not field.proto3_optional
                if not is_repeated and field.type != FieldProto.TYPE_MESSAGE and not in_real_oneof \
                        and not field.proto3_optional:
                    problems.append(f"{file.name}: {path} - a single value without optional")
                needs_bound = is_repeated or field.type in (FieldProto.TYPE_STRING, FieldProto.TYPE_BYTES)
                if needs_bound and path not in bounded:
                    problems.append(f"{file.name}: {path} - no size bound")
        for enum, parent in _enums(file):
            zero = [value for value in enum.value if value.number == 0]
            prefix = _screaming_snake(enum.name)
            if not zero or zero[0].name != f"{prefix}_UNSPECIFIED":
                problems.append(f"{file.name}: {parent}.{enum.name} - value 0 must be {prefix}_UNSPECIFIED")
    for message in TOP_LEVEL:
        field = fields.get((message, 1))
        if field is None or field.name != "v" or field.type != FieldProto.TYPE_UINT32:
            problems.append(f"{message}: field 1 must be uint32 v")
    for message, number, name, field_type, type_name in FIXED_FOR_EVER:
        field = fields.get((message, number))
        if field is None or field.name != name or field.type != field_type or field.type_name != type_name:
            problems.append(f"{message}: field {number} must be {name}, its type for ever")
    limits = {bound.path: bound.value for bound in schema.bounds() if bound.rule == "max_items"}
    if limits.get(FAULT_ACK_IDS, 0) < limits.get(FAULT_REPORT_ROWS, 0) + FAULT_ACK_EXTRA_IDS:
        problems.append(f"{FAULT_ACK_IDS} ({limits.get(FAULT_ACK_IDS)}) must be >= "
                        f"{FAULT_REPORT_ROWS} ({limits.get(FAULT_REPORT_ROWS)}) + {FAULT_ACK_EXTRA_IDS}")
    return problems


def check_nanopb(_schema) -> list[str]:
    try:
        return [f"{name} - run tools/gen_nanopb.py" for name in gen_nanopb.check()]
    except gen_nanopb.GenerationError as error:
        return [str(error)]


def check_samples_regenerated(_schema) -> list[str]:
    result = subprocess.run([sys.executable, "-m", "samplegen", "--check"], cwd=paths.TOOLS,
                            capture_output=True, text=True)
    return [] if result.returncode == 0 else (result.stdout + result.stderr).strip().splitlines()


def check_all_set(schema) -> list[str]:
    """Every field of the reply, those of its inner messages too, is set in at least one good reply."""
    if any((paths.SAMPLES / "good" / "batch").glob("*.bin")):
        return ["good batches exist: their half of check 7 is to be written with them"]
    print("    (no good batches yet: they come with the device's batch writer)")
    reply_class = schema.message_class(f"{V1}.Reply")
    already_set = set()
    for payload_file in sorted((paths.SAMPLES / "good" / "reply").glob("*.payload.bin")):
        already_set |= _set_fields(reply_class.FromString(payload_file.read_bytes()))
    problems = [f"{path}: set in no good reply"
                for path in _all_fields(reply_class.DESCRIPTOR) if path not in already_set]
    problems += [f"{path}: set in a good reply now - take it off NOT_SET_YET"
                 for path in NOT_SET_YET if path in already_set]
    return problems


def _all_fields(message_type) -> list[str]:
    """The full names of a message's fields and of its inner messages', without those not set yet."""
    names = []
    for field in message_type.fields:
        if field.full_name in NOT_SET_YET:
            continue
        names.append(field.full_name)
        if field.message_type is not None:
            names += _all_fields(field.message_type)
    return names


def _set_fields(message) -> set[str]:
    """The full names of the fields set in a message and in its inner messages."""
    names = set()
    for field, value in message.ListFields():
        names.add(field.full_name)
        if field.message_type is not None:
            for inner in value if field.is_repeated else [value]:
                names |= _set_fields(inner)
    return names


def check_payload_decode(schema) -> list[str]:
    problems = []
    for message_file in sorted(paths.SAMPLES.rglob("*.bin")):
        relative = message_file.relative_to(paths.SAMPLES).as_posix()
        if relative.startswith(("vectors/", "keys/")) or relative.endswith(".payload.bin"):
            continue
        type_name = f"{V1}.Batch" if "/batch/" in f"/{relative}" else f"{V1}.Reply"
        if relative.startswith("good/"):
            expected = "ok"
        else:
            verdict_file = message_file.with_name(message_file.name[:-4] + ".verdict.json")
            if not verdict_file.exists():
                problems.append(f"{relative}: no verdict file")
                continue
            expected = json.loads(verdict_file.read_text(encoding="ascii"))["payload_decode"]
        if expected == "not_reached":
            continue
        actual = _decode(schema, type_name, message_file.read_bytes())
        if actual != expected:
            problems.append(f"{relative}: the reference protobuf gives {actual}, the verdict says {expected}")
    return problems


def _decode(schema, type_name: str, message: bytes) -> str:
    try:
        payload = cbor2.loads(message).value[2]
        schema.message_class(type_name).FromString(payload)
        return "ok"
    except DecodeError:
        return "fails"
    except Exception:
        return "envelope does not parse"


def _enums(file):
    for enum in file.enum_type:
        yield enum, file.package
    for message, parent in messages(file):
        for enum in message.enum_type:
            yield enum, f"{parent}.{message.name}"


def _screaming_snake(name: str) -> str:
    return "".join(("_" + c if c.isupper() and i else c) for i, c in enumerate(name)).upper()


CHECKS = (
    ("1 buf lint", check_lint),
    ("2 buf breaking", check_breaking),
    ("3 release bounds", check_release_bounds),
    ("4 descriptor rules", check_descriptor),
    ("5 nanopb regenerated", check_nanopb),
    ("6 samples regenerated", check_samples_regenerated),
    ("7 all-set samples", check_all_set),
    ("8 payload decode", check_payload_decode),
)


def main() -> int:
    try:
        cose.deterministic_self_test()
        buf.check_version()
        schema = Schema(buf.build())
    except buf.ToolError as error:
        print(error, file=sys.stderr)
        return 1
    failed = 0
    for title, check in CHECKS:
        print(f"check {title}")
        problems = check(schema)
        for problem in problems:
            print(f"    FAIL {problem}")
        failed += bool(problems)
    print("contract checks: " + ("all passed" if not failed else f"{failed} failed"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
