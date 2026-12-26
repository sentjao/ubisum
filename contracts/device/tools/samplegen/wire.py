"""The protobuf wire format at the top level of a payload, for the mutations of
the case methods: a payload read as its fields in order, changed, and written
again. Bytes, not messages: a mutation may break what a message cannot hold -
a length past the end, a field of the wrong wire type.
"""

from dataclasses import dataclass

VARINT = 0
LEN = 2


@dataclass
class Field:
    number: int
    wire_type: int
    value: int | bytes                   # an int for a varint, the bytes for a length-delimited field


def varint(value: int) -> bytes:
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        if value:
            out.append(byte | 0x80)
        else:
            out.append(byte)
            return bytes(out)


def _read_varint(data: bytes, at: int) -> tuple[int, int]:
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 0x7F) << shift
        shift += 7
        if not byte & 0x80:
            return value, at


def parse(payload: bytes) -> list[Field]:
    """A sound payload's top-level fields, varint and length-delimited only."""
    fields, at = [], 0
    while at < len(payload):
        key, at = _read_varint(payload, at)
        number, wire_type = key >> 3, key & 7
        if wire_type == VARINT:
            value, at = _read_varint(payload, at)
        elif wire_type == LEN:
            length, at = _read_varint(payload, at)
            value, at = payload[at:at + length], at + length
        else:
            raise ValueError(f"field {number}: wire type {wire_type} is not used by the protocol")
        fields.append(Field(number, wire_type, value))
    return fields


def encode(field: Field) -> bytes:
    key = varint(field.number << 3 | field.wire_type)
    if field.wire_type == VARINT:
        return key + varint(field.value)
    return key + varint(len(field.value)) + field.value


def serialize(fields: list[Field]) -> bytes:
    return b"".join(encode(field) for field in fields)


def get(fields: list[Field], number: int) -> Field:
    """The one field of that number."""
    found = [field for field in fields if field.number == number]
    if len(found) != 1:
        raise ValueError(f"field {number}: {len(found)} occurrences, expected one")
    return found[0]


def without(fields: list[Field], number: int) -> list[Field]:
    get(fields, number)
    return [field for field in fields if field.number != number]


def replaced(fields: list[Field], new: Field) -> list[Field]:
    """The field of new's number replaced in place."""
    get(fields, new.number)
    return [new if field.number == new.number else field for field in fields]
