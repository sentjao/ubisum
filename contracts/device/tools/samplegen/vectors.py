"""The test vectors: the worked examples of the spec, made with the two test key pairs.

Both sides' tests run them: the GUID byte order of a kid, the RFC 6979 vector,
and one batch and its reply with every intermediate value of the envelope - the
protected header, the signing input and its hash, the signature, the message,
the batch digest.
"""

import hashlib

from google.protobuf import text_format

from devicecontract import cose, keys
from devicecontract.schema import Schema

V1 = "ubisum.device.protocol.v1"


def build(schema: Schema) -> dict[str, bytes]:
    """Every vector file: its name below vectors/ and its bytes."""
    device = keys.load(keys.TEST_DEVICE)
    cloud = keys.load(keys.TEST_CLOUD)
    files = {}
    files["kid-guid.json"] = _json(_kid_guid())
    files["rfc6979-a25.json"] = _json(_rfc6979())

    batch_payload = _batch(schema, device.kid)
    batch = _envelope("batch", device, batch_payload, schema.message_class(f"{V1}.Batch"))
    files["batch-envelope.bin"] = batch.pop("message_bytes")
    files["batch-envelope.json"] = _json(batch)

    reply_payload = _reply(schema, device.kid, bytes.fromhex(batch["batch_digest"]))
    reply = _envelope("reply", cloud, reply_payload, schema.message_class(f"{V1}.Reply"))
    files["reply-envelope.bin"] = reply.pop("message_bytes")
    files["reply-envelope.json"] = _json(reply)
    return files


def _kid_guid() -> dict:
    text = keys.TEST_KIDS[keys.TEST_DEVICE]
    wire = keys.kid_bytes(text)
    dotnet_little_endian = wire[3::-1] + wire[5:3:-1] + wire[7:5:-1] + wire[8:]
    return {
        "text": text,
        "wire_rfc9562": wire.hex(),
        "dotnet_to_byte_array_wrong": dotnet_little_endian.hex(),
        "note": "the wire carries the bytes as the text reads; .NET: ToByteArray(bigEndian: true)",
    }


def _rfc6979() -> dict:
    return {
        "curve": "P-256",
        "hash": "SHA-256",
        "private_key": f"{cose.RFC6979_PRIVATE:064x}",
        "message_ascii": cose.RFC6979_MESSAGE.decode("ascii"),
        "r": f"{cose.RFC6979_R:064x}",
        "s": f"{cose.RFC6979_S:064x}",
        "note": "RFC 6979 A.2.5; s is high (above n/2), and verifiers must accept it",
    }


def _batch(schema: Schema, device_kid: bytes) -> bytes:
    """Batch 17 of a device in its third life, the last command 42, one ACK item."""
    batch = schema.message_class(f"{V1}.Batch")()
    batch.v = 1
    batch.device_id = device_kid
    batch.boot_epoch = 3
    batch.batch_id = 17
    batch.last_cmd_seq = 42
    batch.config_hash = hashlib.sha256(b"example configuration").digest()[:16]
    batch.reply_timeout_s = 30
    batch.reply_faults.count = 0
    item = batch.items.add()
    item.seq = 1001
    item.ts_unix_s = 1794562200
    item.sync_age_s = 3600
    item.age_ms = 1500
    item.ack.cmd_seq = 42
    return batch.SerializeToString(deterministic=True)


def _reply(schema: Schema, device_kid: bytes, digest: bytes) -> bytes:
    """The acknowledgement of batch 17 two seconds later, with STOLEN as command 43."""
    reply = schema.message_class(f"{V1}.Reply")()
    reply.v = 1
    reply.device_id = device_kid
    reply.batch_digest = digest
    reply.ack_batch = 17
    reply.server_time_unix_s = 1794562202
    command = reply.commands.add()
    command.cmd_seq = 43
    command.stolen.SetInParent()
    return reply.SerializeToString(deterministic=True)


def _envelope(kind: str, signer: keys.KeyPair, payload: bytes, message_class) -> dict:
    protected = cose.protected_header(signer.kid)
    to_sign = cose.signing_input(protected, payload)
    signature = cose.sign(signer.private, to_sign)
    if not cose.verify(signer.public, to_sign, signature):
        raise SystemExit(f"the {kind} vector's signature does not verify")
    message = cose.message(protected, payload, signature)
    parsed = message_class.FromString(payload)
    return {
        "kind": kind,
        "signed_by": signer.name,
        "kid": signer.kid.hex(),
        "payload": payload.hex(),
        "payload_text": text_format.MessageToString(parsed, as_utf8=False),
        "protected_header": protected.hex(),
        "signing_input": to_sign.hex(),
        "signing_input_sha256": hashlib.sha256(to_sign).hexdigest(),
        "r": signature[:32].hex(),
        "s": signature[32:].hex(),
        "message": message.hex(),
        "batch_digest_input": cose.digest_input(protected, payload, signature).hex(),
        "batch_digest": cose.batch_digest(protected, payload, signature).hex(),
        "message_bytes": message,
    }


def _json(value: dict) -> bytes:
    import json
    return (json.dumps(value, indent=2, sort_keys=True, ensure_ascii=True) + "\n").encode("ascii")
