#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Operations of the services and drivers, each with a loop-side guard limit
// (event loop spec section 12.2). The kind goes into the fault report: every
// chip that posts events has its own kind, so a returned device shows which
// chip hung (decision J5).
enum class OperationKind : uint8_t {
    KeySearch,
    Pairing,
    TamperConfirm,
    BatteryCheck,      // DISCHARGED-on-charger battery recheck (decision G9).
    GnssFix,
    ParkingFix,
    CellScan,
    RadioSwitch,
    ModemAttach,
    ModemFirstAttach,
    Session,
    XtraDownload,
    ModemRecovery,
    OtaDownload,
    OtaSelfTest,
    MotionRead,        // Motion-sensor driver reads its latch (decision J5).
    PmuRead,           // PMU driver reads its registers (decision J5).
    // New values go to the end only, and update kOperationKindCount below.
};

constexpr const char* operationName(OperationKind k) {
    switch (k) {
        case OperationKind::KeySearch:        return "KeySearch";
        case OperationKind::Pairing:          return "Pairing";
        case OperationKind::TamperConfirm:    return "TamperConfirm";
        case OperationKind::BatteryCheck:     return "BatteryCheck";
        case OperationKind::GnssFix:          return "GnssFix";
        case OperationKind::ParkingFix:       return "ParkingFix";
        case OperationKind::CellScan:         return "CellScan";
        case OperationKind::RadioSwitch:      return "RadioSwitch";
        case OperationKind::ModemAttach:      return "ModemAttach";
        case OperationKind::ModemFirstAttach: return "ModemFirstAttach";
        case OperationKind::Session:          return "Session";
        case OperationKind::XtraDownload:     return "XtraDownload";
        case OperationKind::ModemRecovery:    return "ModemRecovery";
        case OperationKind::OtaDownload:      return "OtaDownload";
        case OperationKind::OtaSelfTest:      return "OtaSelfTest";
        case OperationKind::MotionRead:       return "MotionRead";
        case OperationKind::PmuRead:          return "PmuRead";
    }
    return "?";
}

inline constexpr size_t kOperationKindCount = static_cast<size_t>(OperationKind::PmuRead) + 1;

static_assert(operationName(static_cast<OperationKind>(kOperationKindCount))[0] == '?',
              "kOperationKindCount is out of date");

} // namespace ubisum
