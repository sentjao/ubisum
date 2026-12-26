# The device contract

The protocol between the device and the cloud: one buf module, owned by both sides. A change of the protocol is one commit for both sides.

## Contents

- [What is here](#what-is-here)
- [The tools, once per machine](#the-tools-once-per-machine)
- [Commands](#commands)
- [Rules](#rules)
- [Upgrading a pinned tool](#upgrading-a-pinned-tool)

## What is here

| Path | Content | Written by |
|---|---|---|
| `buf.yaml`, `buf.lock` | The module: lint STANDARD (the version probe's package has no version, by design), breaking FILE, protovalidate pinned | hand; `buf.lock` by `buf dep update` |
| `ubisum/device/protocol/version_probe.proto` | `VersionProbe` - field 1 `v` of any top-level message | hand |
| `ubisum/device/protocol/v1/protocol.proto` | Protocol v1: the batch, the reply, the item and command bodies | hand |
| `nanopb/protocol.options` | The device's nanopb options, from the size bounds | `tools/gen_nanopb.py` |
| `../../firmware/components/protocol/generated/` | nanopb's C code for the device | `tools/gen_nanopb.py` |
| `samples/protocol/v1/keys/` | The two test key pairs - no secret, for tests only; kids `7e57c10d-…` (cloud) and `7e57de71-…` (device) | `python -m samplegen --new-test-keys`, once |
| `samples/protocol/v1/vectors/` | The test vectors: a kid's byte order, RFC 6979 A.2.5, one batch and its reply with every value of the envelope | `python -m samplegen` |
| `samples/protocol/v1/good/reply/` | The backend's replies, all to the vector's batch 17: the payload (`<name>.payload.bin`), and the whole message signed with the test cloud key (`<name>.bin`, `<name>.txt`) | the payload by the backend's reply writer (`ReplySamplesTests`); the signed message by `python -m samplegen` |
| `samples/protocol/v1/good/batch/` | The device's batches - none yet | the device's batch writer's test |
| `samples/protocol/v1/invalid/` | One sample per invalid case: `.bin`, `.txt`, `.verdict.json` | `python -m samplegen`, from the case methods registered in `tools/samplegen/cases.py` (the replies' in `reply_cases.py`) |
| `tools/` | The generator, the checks, the nanopb generation, the image check | hand |

## The tools, once per machine

- **buf 1.75.0** - the only `.proto` compiler. Windows: `winget install bufbuild.buf --version 1.75.0` (or `npm install -g @bufbuild/buf@1.75.0`). The tools refuse another version. `UBISUM_BUF` may point to the executable.
- **Python 3.12 or later**, and the pinned environment in `tools/.venv` (git-ignored):

```
cd contracts\device\tools
py -3.12 -m venv .venv
.venv\Scripts\python -m pip install --require-hashes -r requirements.txt
```

- **The nanopb submodule** `firmware/third_party/nanopb` at 0.4.9.1 - the device compiles its runtime; `gen_nanopb.py` refuses to run when its version differs from the generator's.

## Commands

From `contracts\device`, with `tools\.venv\Scripts\python` (`python` below):

| Command | What it does |
|---|---|
| `python tools\check.py` | All contract checks - **first in the commit order** |
| `python tools\gen_nanopb.py` | Regenerates the nanopb options and code after a `.proto` change |
| `cd tools` then `python -m samplegen` | Regenerates the vectors and the invalid samples, signs the good replies |
| `dotnet run --project Ubisum.Gateway.Host.Tests -- -explicit only`, from `backend\hosts\gateway` | Writes the payload of a new good reply (a new line in `ReplySamplesTests.cs`), never over an existing file; then `python -m samplegen` signs it |
| `python tools\test_server.py [--tls <folder>] [--port N]` | A TEST stand-in for the batch endpoint on 127.0.0.1, for the firmware's host device (K-119, FW-55): verifies, prints, acknowledges; with `--tls`, HTTPS as the Gateway's for the modem, a throw-away root written to `<folder>/test-tls-root.der` |
| `python tools\check_image.py ..\..\firmware\build\ubisum.bin` | No test or example key in the firmware image - after every `idf.py build` |
| `buf dep update` | Writes `buf.lock` (protovalidate) - once, and to upgrade it |

The commit order with the contract: `git --no-pager diff` → (delete `firmware\sdkconfig` if `sdkconfig.defaults` changed) → `check.py` → `cmake --build` and `ctest` → `idf.py build` and `check_image.py` → `git add` / `git commit` / `git push`.

## Rules

- **Nobody edits a generated file by hand** - the options, the C code, a `.bin`, a `.txt`, a `.verdict.json`: the checks regenerate and compare.
- **A field number and a field name are for ever.** Within a package version a published field or enum value is never deleted: it stays, marked `[deprecated = true]` (`buf breaking` FILE refuses a deletion even with `reserved`). **The device never writes it; the server always does**, while the package version lives, mapped from the new field - an older firmware in the field may read only the old field. The "all set" check follows: absent in the device's samples, present in the server's. Its number and name go to `reserved` only when a new package version drops it - never "for later".
- **A name is never a reason for a new field or enum:** an imprecise name stays and gets a comment.
- **Only size bounds in the `.proto`** (`string.max_bytes`, `bytes.len` / `max_len`, `repeated.max_items`); value rules live in the validators of each side.
- **Every single value is `optional`**; value 0 of every enum is `<ENUM>_UNSPECIFIED`.
- **Good samples come only from the real writers;** an invalid case is a good sample plus one mutation, with its expected verdicts written by a person.
- **The test keys never reach a device:** `check_image.py` after every build; the provisioning step and the backend's registry and Gateway refuse them.
- **Line endings:** `.gitattributes` keeps the samples byte for byte and the generated files LF; the tools write LF on every system.

## Upgrading a pinned tool

- **A Python package:** edit `tools/requirements.in` if needed, then `pip-compile --generate-hashes --allow-unsafe --strip-extras requirements.in` (pip-tools, in the same `.venv`), reinstall, regenerate everything, run `check.py`; a commit of its own.
- **nanopb:** the submodule, `requirements.in` and `NANOPB_VERSION` in `gen_nanopb.py` together; regenerate; a commit of its own, with the PC tests and the image check.
- **buf:** `BUF_VERSION` in `tools/devicecontract/buf.py` and this file.
