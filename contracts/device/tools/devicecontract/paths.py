"""Where things are, relative to this file - the tools run from any working directory."""

from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
CONTRACT = TOOLS.parent
REPO = CONTRACT.parents[1]

PROTO_FILES = (
    "ubisum/device/protocol/version_probe.proto",
    "ubisum/device/protocol/v1/protocol.proto",
)

NANOPB_OPTIONS = CONTRACT / "nanopb" / "protocol.options"
NANOPB_OUTPUT = REPO / "firmware" / "components" / "protocol" / "generated"
NANOPB_SUBMODULE = REPO / "firmware" / "third_party" / "nanopb"

SAMPLES = CONTRACT / "samples" / "protocol" / "v1"
KEYS = SAMPLES / "keys"
VECTORS = SAMPLES / "vectors"
