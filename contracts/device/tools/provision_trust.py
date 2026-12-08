"""Builds a device's trust partition: the cloud's public keys, written at production.

    python contracts/device/tools/provision_trust.py --kid <GUID> --key <public key> --out trust.bin
        [--reserve-kid <GUID> --reserve-key <public key>]

The public key: SubjectPublicKeyInfo, DER or PEM, P-256 only. Run it inside the
ESP-IDF environment: the partition is built by ESP-IDF's nvs_partition_gen.py.

The partition holds namespace "trust" with one record per key, 81 bytes each:
the kid (16 bytes, RFC 9562 order) and the uncompressed point (65 bytes) -
"cloud" for the working key, "reserve" for the reserve key. The firmware reads
"cloud" only (NvsCloudKeyStore).

Refuses every kid and every public key on the deny list (the test pairs and the
spec's example keys): no such key is ever written into a device. Flashes
nothing: it prints the esptool command for the partition's offset.
"""

import argparse
import csv
import os
import subprocess
import sys
import tempfile
import uuid
from pathlib import Path

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec

sys.path.insert(0, str(Path(__file__).resolve().parent))

from devicecontract import denylist  # noqa: E402

PARTITION = "trust"
NAMESPACE = "trust"
PARTITION_TABLE = Path(__file__).resolve().parents[3] / "firmware" / "partitions.csv"


def fail(message: str) -> None:
    raise SystemExit(f"refused: {message}")


def read_kid(text: str) -> bytes:
    try:
        kid = uuid.UUID(text).bytes
    except ValueError:
        fail(f"{text!r} is not a GUID")
    if kid == bytes(16):
        fail("the nil GUID is not a kid")
    return kid


def read_point(path: str) -> bytes:
    data = Path(path).read_bytes()
    try:
        key = (serialization.load_pem_public_key(data) if data.lstrip().startswith(b"-----")
               else serialization.load_der_public_key(data))
    except ValueError as error:
        fail(f"{path}: not a public key ({error})")
    if not isinstance(key, ec.EllipticCurvePublicKey) or not isinstance(key.curve, ec.SECP256R1):
        fail(f"{path}: not a P-256 public key")
    return key.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint)


def check_not_denied(role: str, kid: bytes, point: bytes) -> None:
    for pattern in denylist.patterns():
        if pattern.data in (kid, point):
            fail(f"the {role} key: {pattern.owner}'s {pattern.what} is on the deny list")


def partition_place() -> tuple[str, str]:
    """The trust partition's offset and size, from the firmware's partition table."""
    with PARTITION_TABLE.open(encoding="ascii") as table:
        rows = [row for row in csv.reader(line for line in table if not line.lstrip().startswith("#"))]
    for row in rows:
        cells = [cell.strip() for cell in row]
        if cells and cells[0] == PARTITION:
            return cells[3], cells[4]
    fail(f"no {PARTITION} partition in {PARTITION_TABLE}")
    raise AssertionError


def build(records: dict[str, bytes], out: Path, size: str) -> None:
    generator = Path(os.environ.get("IDF_PATH", "")) / "components" / "nvs_flash" / "nvs_partition_generator" / "nvs_partition_gen.py"
    if not generator.is_file():
        fail("nvs_partition_gen.py not found: run inside the ESP-IDF environment (IDF_PATH)")
    with tempfile.TemporaryDirectory() as folder:
        listing = Path(folder) / "trust.csv"
        with listing.open("w", newline="", encoding="ascii") as file:
            writer = csv.writer(file)
            writer.writerow(["key", "type", "encoding", "value"])
            writer.writerow([NAMESPACE, "namespace", "", ""])
            for key, value in records.items():
                writer.writerow([key, "data", "hex2bin", value.hex()])
        result = subprocess.run([sys.executable, str(generator), "generate", str(listing), str(out), size],
                                capture_output=True, text=True)
        if result.returncode != 0:
            sys.stderr.write(result.stdout + result.stderr)
            fail("nvs_partition_gen.py failed")
    image = out.read_bytes()
    for key, value in records.items():
        if value not in image:
            out.unlink()
            fail(f"the {key} record is not in the built partition")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--kid", required=True, help="the working key's kid (GUID text)")
    parser.add_argument("--key", required=True, help="the working key (SubjectPublicKeyInfo, DER or PEM)")
    parser.add_argument("--reserve-kid", help="the reserve key's kid (GUID text)")
    parser.add_argument("--reserve-key", help="the reserve key (SubjectPublicKeyInfo, DER or PEM)")
    parser.add_argument("--out", required=True, type=Path, help="the partition image to write")
    args = parser.parse_args()
    if (args.reserve_kid is None) != (args.reserve_key is None):
        fail("the reserve key needs both --reserve-kid and --reserve-key")

    records = {}
    keys = [("cloud", "working", args.kid, args.key)]
    if args.reserve_kid is not None:
        keys.append(("reserve", "reserve", args.reserve_kid, args.reserve_key))
    for record, role, kid_text, key_path in keys:
        kid, point = read_kid(kid_text), read_point(key_path)
        check_not_denied(role, kid, point)
        records[record] = kid + point
    if len(records) == 2 and (records["cloud"][:16] == records["reserve"][:16]
                              or records["cloud"][16:] == records["reserve"][16:]):
        fail("the working and the reserve key share a kid or a key")

    offset, size = partition_place()
    build(records, args.out, size)
    print(f"{args.out}: the {PARTITION} partition, {', '.join(records)}")
    print(f"flash it with: esptool.py --chip esp32s3 -p <PORT> write_flash {offset} {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
