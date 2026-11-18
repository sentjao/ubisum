#pragma once
#include "core/Event.h"
#include "core/IConfigIntake.h"
#include "core/commands/DecodedCommand.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <string_view>

namespace ubisum::fakes {

// The data a test's SET_CONFIG and OTA point to: static, so they outlive any
// decode.
inline constexpr std::array<uint8_t, 4> kTestConfigBytes{0xC0, 0xF1, 0x60, 0x01};
inline constexpr ConfigHash kTestConfigHash{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
inline constexpr std::string_view kTestImagePath = "/images/ubisum-2.bin";

// A command as the reply reader would decode it, for the command events a test
// names: SET_CONFIG with the test's bytes, OTA with the given limit.
inline DecodedCommand decodedFrom(const Event& e, uint64_t otaLimitUs)
{
    switch (e.type()) {
        case EventType::CmdStolen:        return DecodedCommand::stolen();
        case EventType::CmdCloseIncident: return DecodedCommand::closeIncident(e.incidentId());
        case EventType::CmdCloseStolen:   return DecodedCommand::closeStolen(e.incidentId());
        case EventType::CmdSetConfig:     return DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash);
        case EventType::CmdOta:           return DecodedCommand::ota(otaLimitUs, kTestImagePath);
        case EventType::CmdRefused:       return DecodedCommand::refused(e.refusal());
        case EventType::BindingComplete:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::TamperA:
        case EventType::TamperB:
        case EventType::Timer:
        case EventType::BatteryReserve:
        case EventType::BatteryRecovered:
        case EventType::OtaFinished:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
        case EventType::FaultRecorded:
            break;
    }
    ADD_FAILURE() << eventName(e.type()) << " is not a command";
    return DecodedCommand::stolen();
}

} // namespace ubisum::fakes
