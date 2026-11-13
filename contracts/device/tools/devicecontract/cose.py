"""The envelope: COSE_Sign1 with ES256, in the one shape both sides write.

protected = {1: -7, 4: kid}, unprotected = {}, the payload attached, the
signature r || s of 64 bytes, deterministic (RFC 6979).
"""

import hashlib

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature, encode_dss_signature

TAG_SIGN1 = b"\xd2"
EMPTY_MAP = b"\xa0"
SIGNATURE1_CONTEXT = b"\x6aSignature1"
DIGEST_LENGTH = 16


def byte_string(data: bytes) -> bytes:
    """A CBOR byte string in the shortest form."""
    length = len(data)
    if length < 24:
        head = bytes([0x40 | length])
    elif length < 0x100:
        head = bytes([0x58, length])
    elif length < 0x10000:
        head = bytes([0x59]) + length.to_bytes(2, "big")
    else:
        head = bytes([0x5A]) + length.to_bytes(4, "big")
    return head + data


def protected_header(kid: bytes) -> bytes:
    """The serialized protected header {1: -7, 4: kid} - its contents, not yet a byte string."""
    if len(kid) != 16:
        raise ValueError("a kid is 16 bytes")
    return b"\xa2\x01\x26\x04\x50" + kid


def signing_input(protected: bytes, payload: bytes) -> bytes:
    """Sig_structure1 = ["Signature1", protected, h'', payload] (RFC 9052 4.4)."""
    return b"\x84" + SIGNATURE1_CONTEXT + byte_string(protected) + b"\x40" + byte_string(payload)


def sign(key: ec.EllipticCurvePrivateKey, data: bytes) -> bytes:
    """ECDSA P-256 SHA-256, deterministic (RFC 6979), as r || s."""
    der = key.sign(data, ec.ECDSA(hashes.SHA256(), deterministic_signing=True))
    r, s = decode_dss_signature(der)
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def verify(key: ec.EllipticCurvePublicKey, data: bytes, signature: bytes) -> bool:
    if len(signature) != 64:
        return False
    der = encode_dss_signature(int.from_bytes(signature[:32], "big"), int.from_bytes(signature[32:], "big"))
    try:
        key.verify(der, data, ec.ECDSA(hashes.SHA256()))
        return True
    except Exception:
        return False


def message(protected: bytes, payload: bytes, signature: bytes) -> bytes:
    """The whole COSE_Sign1: tag 18, [protected, {}, payload, signature]."""
    return (TAG_SIGN1 + b"\x84" + byte_string(protected) + EMPTY_MAP
            + byte_string(payload) + byte_string(signature))


def digest_input(protected: bytes, payload: bytes, signature: bytes) -> bytes:
    """The array of the three byte strings exactly as sent, in the shortest form."""
    return b"\x83" + byte_string(protected) + byte_string(payload) + byte_string(signature)


def batch_digest(protected: bytes, payload: bytes, signature: bytes) -> bytes:
    """The first 16 bytes of SHA-256 over digest_input."""
    return hashlib.sha256(digest_input(protected, payload, signature)).digest()[:DIGEST_LENGTH]


def sign_message(key: ec.EllipticCurvePrivateKey, kid: bytes, payload: bytes) -> bytes:
    protected = protected_header(kid)
    return message(protected, payload, sign(key, signing_input(protected, payload)))


# RFC 6979 A.2.5: P-256, SHA-256, the message "sample".
RFC6979_PRIVATE = 0xC9AFA9D845BA75166B5C215767B1D6934E50C3DB36E89B127B8A622B120F6721
RFC6979_MESSAGE = b"sample"
RFC6979_R = 0xEFD48B2AACB6A8FD1140DD9CD45E81D69D2C877B56AAF991C34D0EA84EAF3716
RFC6979_S = 0xF7CB1C942D657C41D436C7A1B6E29F65F3E900DBB9AFF4064DC4AB2F843ACDA8


def deterministic_self_test() -> None:
    """Stops the tools unless the signer gives the published RFC 6979 signature exactly:
    a library that silently signs at random can never change a committed file."""
    key = ec.derive_private_key(RFC6979_PRIVATE, ec.SECP256R1())
    expected = RFC6979_R.to_bytes(32, "big") + RFC6979_S.to_bytes(32, "big")
    if sign(key, RFC6979_MESSAGE) != expected:
        raise SystemExit("RFC 6979 A.2.5 self-test failed: the signer is not deterministic")
