"""Runs buf, the contract's only .proto compiler, at its pinned version."""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from google.protobuf import descriptor_pb2

from . import paths

BUF_VERSION = "1.75.0"


class ToolError(Exception):
    """A tool is missing, has the wrong version, or failed."""


def executable() -> str:
    found = os.environ.get("UBISUM_BUF") or shutil.which("buf")
    if not found:
        raise ToolError(f"buf not found: install buf {BUF_VERSION} (README.md) or set UBISUM_BUF")
    return found


def check_version() -> None:
    version = run(["--version"]).stdout.strip()
    if version != BUF_VERSION:
        raise ToolError(f"buf {version} found, {BUF_VERSION} pinned (README.md)")


def run(args: list[str], cwd: Path = paths.CONTRACT, check: bool = True) -> subprocess.CompletedProcess:
    result = subprocess.run([executable(), *args], cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        raise ToolError(f"buf {' '.join(args)} failed:\n{result.stdout}{result.stderr}")
    return result


def build(source: str = ".", exclude_source_info: bool = False) -> descriptor_pb2.FileDescriptorSet:
    """The descriptor set of the module with its imports (buf build)."""
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "image.binpb"
        args = ["build", source, "-o", str(image)]
        if exclude_source_info:
            args.append("--exclude-source-info")
        run(args)
        return descriptor_pb2.FileDescriptorSet.FromString(image.read_bytes())
