"""The two test key pairs. They hold no secret: they are for tests only.

Generated once (python -m samplegen --new-test-keys) and committed in
samples/protocol/v1/keys/. The kids begin with 7e57 ("test") so a person spots
them in a log; no guard relies on that prefix - every guard compares all bytes.
"""

import uuid
from dataclasses import dataclass

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

from . import paths

TEST_CLOUD = "test-cloud"
TEST_DEVICE = "test-device"

TEST_KIDS = {
    TEST_CLOUD: "7e57c10d-0000-4000-8000-000000000001",
    TEST_DEVICE: "7e57de71-ce00-4000-8000-000000000001",
}


def kid_bytes(text: str) -> bytes:
    """A GUID's 16 bytes in RFC 9562 order - the bytes as the text reads, left to right."""
    return uuid.UUID(text).bytes


@dataclass(frozen=True)
class KeyPair:
    name: str
    kid: bytes
    private: ec.EllipticCurvePrivateKey

    @property
    def public(self) -> ec.EllipticCurvePublicKey:
        return self.private.public_key()

    @property
    def public_uncompressed(self) -> bytes:
        return self.public.public_bytes(serialization.Encoding.X962,
                                        serialization.PublicFormat.UncompressedPoint)

    @property
    def private_scalar(self) -> bytes:
        return self.private.private_numbers().private_value.to_bytes(32, "big")


def _files(name: str):
    return (paths.KEYS / f"{name}.private.pem", paths.KEYS / f"{name}.public.der", paths.KEYS / f"{name}.kid")


def load(name: str) -> KeyPair:
    private_file, public_file, kid_file = _files(name)
    private = serialization.load_pem_private_key(private_file.read_bytes(), password=None)
    kid_text = kid_file.read_text(encoding="ascii").strip()
    if kid_text != TEST_KIDS[name]:
        raise SystemExit(f"{kid_file.name}: {kid_text}, expected {TEST_KIDS[name]}")
    public = serialization.load_der_public_key(public_file.read_bytes())
    if public.public_numbers() != private.public_key().public_numbers():
        raise SystemExit(f"{public_file.name} is not the public key of {private_file.name}")
    return KeyPair(name, kid_bytes(kid_text), private)


def generate_all() -> None:
    """Writes both pairs once; refuses when any of their files exists."""
    existing = [f for name in TEST_KIDS for f in _files(name) if f.exists()]
    if existing:
        raise SystemExit("test keys exist, never regenerated: " + ", ".join(f.name for f in existing))
    paths.KEYS.mkdir(parents=True, exist_ok=True)
    for name, kid in TEST_KIDS.items():
        private_file, public_file, kid_file = _files(name)
        private = ec.generate_private_key(ec.SECP256R1())
        private_file.write_bytes(private.private_bytes(serialization.Encoding.PEM,
                                                       serialization.PrivateFormat.PKCS8,
                                                       serialization.NoEncryption()))
        public_file.write_bytes(private.public_key().public_bytes(serialization.Encoding.DER,
                                                                  serialization.PublicFormat.SubjectPublicKeyInfo))
        kid_file.write_bytes(kid.encode("ascii") + b"\n")
