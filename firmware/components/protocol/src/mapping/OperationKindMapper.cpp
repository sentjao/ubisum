#include "protocol/mapping/OperationKindMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_OperationKind OperationKindMapper::toWire(OperationKind value)
{
    switch (value) {
        case OperationKind::KeySearch:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_KEY_SEARCH;
        case OperationKind::Pairing:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PAIRING;
        case OperationKind::TamperConfirm:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_TAMPER_CONFIRM;
        case OperationKind::BatteryCheck:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_BATTERY_CHECK;
        case OperationKind::GnssFix:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX;
        case OperationKind::ParkingFix:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PARKING_FIX;
        case OperationKind::CellScan:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_CELL_SCAN;
        case OperationKind::RadioSwitch:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_RADIO_SWITCH;
        case OperationKind::ModemAttach:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_ATTACH;
        case OperationKind::ModemFirstAttach:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_FIRST_ATTACH;
        case OperationKind::Session:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_SESSION;
        case OperationKind::ModemRecovery:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_RECOVERY;
        case OperationKind::OtaDownload:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_DOWNLOAD;
        case OperationKind::OtaSelfTest:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_SELF_TEST;
        case OperationKind::MotionRead:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MOTION_READ;
        case OperationKind::PmuRead:
            return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PMU_READ;
    }
    return ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_UNSPECIFIED;
}

std::optional<OperationKind> OperationKindMapper::fromWire(ubisum_device_protocol_v1_OperationKind value)
{
    switch (value) {
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_KEY_SEARCH:
            return OperationKind::KeySearch;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PAIRING:
            return OperationKind::Pairing;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_TAMPER_CONFIRM:
            return OperationKind::TamperConfirm;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_BATTERY_CHECK:
            return OperationKind::BatteryCheck;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX:
            return OperationKind::GnssFix;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PARKING_FIX:
            return OperationKind::ParkingFix;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_CELL_SCAN:
            return OperationKind::CellScan;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_RADIO_SWITCH:
            return OperationKind::RadioSwitch;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_ATTACH:
            return OperationKind::ModemAttach;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_FIRST_ATTACH:
            return OperationKind::ModemFirstAttach;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_SESSION:
            return OperationKind::Session;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_RECOVERY:
            return OperationKind::ModemRecovery;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_DOWNLOAD:
            return OperationKind::OtaDownload;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_SELF_TEST:
            return OperationKind::OtaSelfTest;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MOTION_READ:
            return OperationKind::MotionRead;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PMU_READ:
            return OperationKind::PmuRead;
        case ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
