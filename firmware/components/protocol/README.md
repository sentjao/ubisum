# protocol

The wire format between the device and the cloud: the batch the device writes, the COSE_Sign1 envelope around it, and the reply it reads. Specified in FW-9 (`claude-sync\fw9-draft2.md`, §12).

## Contents
- [What it is](#what-it-is)
- [The third-party code](#the-third-party-code)
- [The folders](#the-folders)

## What it is

- **Hardware-free**, like `core`: no driver and no ESP-IDF call. It is built into the firmware as an ESP-IDF component and into the host tests as a library, from the same files (`protocol_sources.cmake`).
- **Depends on** `core`, nanopb, QCBOR, t_cose and PSA Crypto. `core` never includes `protocol`, and no nanopb type reaches `core`.
- **PSA Crypto is its only crypto API.** On the board it is ESP-IDF's (the `mbedtls` component); on the PC it is TF-PSA-Crypto of the same version, fetched by the host build.

## The third-party code

| Library | Version | Where |
|---|---|---|
| nanopb | 0.4.9.1 | submodule `firmware/third_party/nanopb` |
| QCBOR | 1.6.1 | submodule `firmware/third_party/qcbor` |
| t_cose | 1.2.0, ES256 only | submodule `firmware/third_party/t_cose` |
| TF-PSA-Crypto | 1.1.1 | the board: ESP-IDF v6.1.1; the PC: `FetchContent` |

- Compiled as released, without our warning flags; our own files get them.
- t_cose is configured for ES256 only (P-256 with SHA-256); the other algorithms and the test-only short-circuit signature are compiled out.

## The folders

- `generated/` — nanopb's output for the contract (`contracts/device/`), made by `contracts/device/tools/gen_nanopb.py` and committed; never generated in the build.
- The protocol's own folders (`envelope/`, `batch/`, `reply/`, `commands/`, `mapping/`, `rules/`, `constants/`) come with their steps.
