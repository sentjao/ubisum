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

# The protocol's own code: our warning flags apply to it.
set(PROTOCOL_SOURCES
    # The limits and budgets, proved at build time.
    ${PROTOCOL_DIR}/src/constants/ProtocolLimits.cpp
    # The envelope: the batch's COSE_Sign1 written, the reply's verified; the kid's forms.
    ${PROTOCOL_DIR}/src/envelope/EnvelopeReader.cpp
    ${PROTOCOL_DIR}/src/envelope/EnvelopeWriter.cpp
    ${PROTOCOL_DIR}/src/envelope/KidText.cpp
    ${PROTOCOL_DIR}/src/envelope/ProtectedHeader.cpp
    ${PROTOCOL_DIR}/src/envelope/RandomKid.cpp
    ${PROTOCOL_DIR}/src/envelope/Sha256Stream.cpp
    # Reading a reply: the version probe, the frame, the header and the binding, the counter;
    # applying it on the loop, and its hand-over from the session.
    ${PROTOCOL_DIR}/src/version/VersionReader.cpp
    ${PROTOCOL_DIR}/src/reply/FaultAckDecoder.cpp
    ${PROTOCOL_DIR}/src/reply/PayloadWindow.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyApplier.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyDelivery.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyFaultCounter.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyFrameReader.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyHeaderCheck.cpp
    ${PROTOCOL_DIR}/src/reply/ReplyReader.cpp
    # The session: its batches built on the loop, its own task exchanging them.
    ${PROTOCOL_DIR}/src/session/BatchDesk.cpp
    ${PROTOCOL_DIR}/src/session/OutboxBatchItems.cpp
    ${PROTOCOL_DIR}/src/session/Session.cpp
    # The commands of a reply: their numbers, each body decoded and judged in its turn.
    ${PROTOCOL_DIR}/src/commands/CommandDecoder.cpp
    ${PROTOCOL_DIR}/src/commands/CommandValidator.cpp
    ${PROTOCOL_DIR}/src/commands/ImagePath.cpp
    ${PROTOCOL_DIR}/src/commands/ReplyCommands.cpp
    # The batch payload, and one outbox item as the wire's Item.
    ${PROTOCOL_DIR}/src/batch/BatchWriter.cpp
    ${PROTOCOL_DIR}/src/batch/FaultReportMapper.cpp
    ${PROTOCOL_DIR}/src/batch/ItemMapper.cpp
    ${PROTOCOL_DIR}/src/batch/LocationMapper.cpp
    ${PROTOCOL_DIR}/src/batch/ObservationAge.cpp
    ${PROTOCOL_DIR}/src/batch/StatusReportMapper.cpp
    # The v1 required-field table, as data.
    ${PROTOCOL_DIR}/src/rules/RequiredFieldsV1.cpp
    # The enum mappers: internal values to the wire's and back.
    ${PROTOCOL_DIR}/src/mapping/AntennaMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/CounterMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/DepletedCauseMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/EventTypeMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/FaultKindMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/HelloReasonMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/InvalidReasonMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/MachineStateMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/MovementMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/NackReasonMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/OperationKindMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/OtaOutcomeMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/PowerModeMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/ResetReasonMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/StateReasonMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/WakeReasonMapper.cpp
    # A fault row's detail: its mappers, and the 16-bit detail as the wire's typed branch.
    ${PROTOCOL_DIR}/src/mapping/AwakeLimitCauseMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/ContractIdMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/FaultDetailMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/SnapshotFieldMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/StateMachineErrorKindMapper.cpp
    ${PROTOCOL_DIR}/src/mapping/TimerEntryMapper.cpp
)

set(PROTOCOL_INCLUDE_DIRS
    ${PROTOCOL_DIR}/include
)

# The third-party code's headers (and the generated code's).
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
