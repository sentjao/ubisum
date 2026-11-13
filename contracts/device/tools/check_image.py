"""No firmware image may hold a test key or an example key - run after every idf.py build.

    python contracts/device/tools/check_image.py firmware/build/ubisum.bin

Compares bytes, not names: a key can reach an image through a test header
included by mistake or a constant copied into production code. Looks for each
denied key's private scalar, public key (uncompressed and raw) and kid.
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from devicecontract import denylist  # noqa: E402


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    patterns = denylist.patterns()
    found = 0
    for name in sys.argv[1:]:
        image = Path(name).read_bytes()
        for pattern in patterns:
            offset = image.find(pattern.data)
            if offset >= 0:
                print(f"FAIL {name}: {pattern.owner} {pattern.what} at offset {offset:#x}")
                found += 1
        print(f"{name}: {len(image)} bytes, {len(patterns)} patterns, {found} found")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
