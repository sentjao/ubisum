"""Keys that must never reach a device: the two test pairs and the two example keys
of the protocol spec's worked examples (one of them is RFC 6979's published key).

Used by check_image.py (no such key in a firmware image) and, later, by the
provisioning step (no such cloud key written into a device).
"""

from dataclasses import dataclass

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

from . import keys

# The example keys and kids of the spec's worked examples.
EXAMPLE_KEYS = {
    "example-device (RFC 6979 A.2.5)": (
        0xC9AFA9D845BA75166B5C215767B1D6934E50C3DB36E89B127B8A622B120F6721,
        "0f1e2d3c-4b5a-4697-a877-665544332211"),
    "example-cloud": (
        0x4EA6B1CCC61D124A83EF26FDA8D61C162AC911B79432CD11FC4D460E6DF92B32,
        "9b8a7c6d-5e4f-4a3b-9c2d-1e0f2a3b4c5d"),
}


@dataclass(frozen=True)
class Pattern:
    owner: str
    what: str
    data: bytes


def patterns() -> list[Pattern]:
    """Every byte form a denied key or kid can take in an image."""
    found = []
    entries = [(pair.name, pair.private, pair.kid) for pair in map(keys.load, keys.TEST_KIDS)]
    entries += [(name, ec.derive_private_key(scalar, ec.SECP256R1()), keys.kid_bytes(kid))
                for name, (scalar, kid) in EXAMPLE_KEYS.items()]
    for owner, private, kid in entries:
        public = private.public_key().public_bytes(serialization.Encoding.X962,
                                                   serialization.PublicFormat.UncompressedPoint)
        found.append(Pattern(owner, "private scalar (32)", private.private_numbers().private_value.to_bytes(32, "big")))
        found.append(Pattern(owner, "public key (65, uncompressed)", public))
        found.append(Pattern(owner, "public key (64, raw)", public[1:]))
        found.append(Pattern(owner, "kid (16)", kid))
    return found
