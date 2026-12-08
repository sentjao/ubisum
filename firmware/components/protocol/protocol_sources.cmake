# The protocol component's sources, include folders and definitions, in one
# list read by both builds: the ESP-IDF component (CMakeLists.txt next to
# this file) and the host build (firmware/host/CMakeLists.txt). Both builds
# compile exactly the same files with the same configuration.
#
# Set PROTOCOL_DIR to this folder before including this file.

set(PROTOCOL_THIRD_PARTY_DIR ${PROTOCOL_DIR}/../../third_party)
set(PROTOCOL_NANOPB_DIR ${PROTOCOL_THIRD_PARTY_DIR}/nanopb)
set(PROTOCOL_QCBOR_DIR ${PROTOCOL_THIRD_PARTY_DIR}/qcbor)
set(PROTOCOL_T_COSE_DIR ${PROTOCOL_THIRD_PARTY_DIR}/t_cose)

foreach(library_header
        ${PROTOCOL_NANOPB_DIR}/pb.h
        ${PROTOCOL_QCBOR_DIR}/inc/qcbor/qcbor.h
        ${PROTOCOL_T_COSE_DIR}/inc/t_cose/t_cose_common.h)
    if(NOT EXISTS ${library_header})
        message(FATAL_ERROR "${library_header} is missing: run `git submodule update --init` in the repository root")
    endif()
endforeach()

# Third-party code, compiled as it is released. Our warning flags are not
# applied to it: it is not our code, and we do not patch it.
set(PROTOCOL_THIRD_PARTY_SOURCES
    # nanopb's runtime: the encoder and decoder the generated code runs on.
    ${PROTOCOL_NANOPB_DIR}/pb_common.c
    ${PROTOCOL_NANOPB_DIR}/pb_encode.c
    ${PROTOCOL_NANOPB_DIR}/pb_decode.c
    # The code nanopb generated from the contract (committed, not generated in the build).
    ${PROTOCOL_DIR}/generated/protocol.pb.c
    ${PROTOCOL_DIR}/generated/version_probe.pb.c
    # QCBOR: the CBOR encoder and decoder under t_cose.
    ${PROTOCOL_QCBOR_DIR}/src/UsefulBuf.c
    ${PROTOCOL_QCBOR_DIR}/src/ieee754.c
    ${PROTOCOL_QCBOR_DIR}/src/qcbor_encode.c
    ${PROTOCOL_QCBOR_DIR}/src/qcbor_decode.c
    ${PROTOCOL_QCBOR_DIR}/src/qcbor_err_to_str.c
    # t_cose: COSE_Sign1 signing and verification over PSA Crypto.
    ${PROTOCOL_T_COSE_DIR}/src/t_cose_parameters.c
    ${PROTOCOL_T_COSE_DIR}/src/t_cose_sign1_sign.c
    ${PROTOCOL_T_COSE_DIR}/src/t_cose_sign1_verify.c
    ${PROTOCOL_T_COSE_DIR}/src/t_cose_util.c
    ${PROTOCOL_T_COSE_DIR}/crypto_adapters/t_cose_psa_crypto.c
)

set(PROTOCOL_PUBLIC_INCLUDE_DIRS
    ${PROTOCOL_DIR}/generated
    ${PROTOCOL_NANOPB_DIR}
    ${PROTOCOL_QCBOR_DIR}/inc
    ${PROTOCOL_T_COSE_DIR}/inc
)

set(PROTOCOL_PRIVATE_INCLUDE_DIRS
    ${PROTOCOL_T_COSE_DIR}/src
)

# t_cose is built for one algorithm, ES256 (P-256 with SHA-256): the only one
# the protocol uses. Every other algorithm is left out of the image, and so is
# the short-circuit signature, a test-only fake signature. Public, so that
# every file including t_cose's headers sees the same configuration.
set(PROTOCOL_PUBLIC_DEFINITIONS
    T_COSE_USE_PSA_CRYPTO=1
    T_COSE_DISABLE_ES384
    T_COSE_DISABLE_ES512
    T_COSE_DISABLE_PS256
    T_COSE_DISABLE_PS384
    T_COSE_DISABLE_PS512
    T_COSE_DISABLE_EDDSA
    T_COSE_DISABLE_SHORT_CIRCUIT_SIGN
)
