"""Entry point: python -m samplegen [--check | --new-test-keys]."""

import argparse
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from devicecontract import buf, cose, keys, paths  # noqa: E402
from devicecontract.schema import Schema  # noqa: E402

from . import cases, good_replies, vectors  # noqa: E402
from .output import write_case, write_tree  # noqa: E402


def generate(root: Path, schema: Schema) -> None:
    """Writes every generated file below root (the samples folder or a temporary one)."""
    write_tree(root / "vectors", vectors.build(schema))
    write_tree(root, good_replies.build(paths.SAMPLES, schema))
    for name, method in sorted(cases.REGISTRY.items()):
        write_case(root, name, method(), schema)


def is_generated(name: str) -> bool:
    """Not the keys, made once, and not what the real writers commit: the replies' payloads, the good batches."""
    if name.startswith(f"{good_replies.FOLDER}/"):
        return not name.endswith(good_replies.PAYLOAD)
    return name.startswith(("vectors/", "invalid/"))


def compare(fresh: Path, committed: Path) -> list[str]:
    """The generated files that differ, are missing, or are left over."""
    def listing(root: Path) -> dict[str, Path]:
        files = {p.relative_to(root).as_posix(): p for p in root.rglob("*") if p.is_file()}
        return {name: path for name, path in files.items() if is_generated(name)}
    new, old = listing(fresh), listing(committed)
    problems = [f"missing: {name}" for name in sorted(new.keys() - old.keys())]
    problems += [f"not generated: {name}" for name in sorted(old.keys() - new.keys())]
    problems += [f"differs: {name}" for name in sorted(new.keys() & old.keys())
                 if new[name].read_bytes() != old[name].read_bytes()]
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(prog="python -m samplegen")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="compare with the committed samples, write nothing")
    mode.add_argument("--new-test-keys", action="store_true", help="write the two test key pairs, once")
    arguments = parser.parse_args()

    cose.deterministic_self_test()
    if arguments.new_test_keys:
        keys.generate_all()
        print(f"written: {paths.KEYS.relative_to(paths.REPO)}")
        return 0
    try:
        schema = Schema(buf.build())
    except buf.ToolError as error:
        print(error, file=sys.stderr)
        return 1
    if arguments.check:
        with tempfile.TemporaryDirectory() as folder:
            generate(Path(folder), schema)
            problems = compare(Path(folder), paths.SAMPLES)
        for problem in problems:
            print(f"{problem} - run python -m samplegen")
        return 1 if problems else 0
    generate(paths.SAMPLES, schema)
    print(f"written: {paths.SAMPLES.relative_to(paths.REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
