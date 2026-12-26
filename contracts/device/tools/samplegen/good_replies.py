"""The good replies: the backend's payloads, signed with the test cloud key.

The backend's reply writer makes the payloads and its test compares them with
the committed <name>.payload.bin byte for byte. The signature is made here,
because .NET's differs at every run and this one never does (RFC 6979). A
payload is only read, never written.
"""

from pathlib import Path

from devicecontract import cose, keys
from devicecontract.schema import Schema

from .output import message_type, text_form

FOLDER = "good/reply"
PAYLOAD = ".payload.bin"


def build(samples: Path, schema: Schema) -> dict[str, bytes]:
    """<name>.bin and <name>.txt of every committed payload: the names below samples and the bytes."""
    cloud = keys.load(keys.TEST_CLOUD)
    files = {}
    for payload_file in sorted((samples / FOLDER).glob(f"*{PAYLOAD}")):
        name = f"{FOLDER}/{payload_file.name.removesuffix(PAYLOAD)}"
        message = cose.sign_message(cloud.private, cloud.kid, payload_file.read_bytes())
        files[f"{name}.bin"] = message
        files[f"{name}.txt"] = text_form(message, message_type(name), schema).encode("utf-8")
    return files
