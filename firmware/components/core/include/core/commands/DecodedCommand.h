#pragma once
#include "core/ICommandReply.h"
#include "core/IConfigIntake.h"
#include "core/Types.h"
#include <cassert>
#include <cstdint>
#include <span>
#include <string_view>

namespace ubisum {

// What a command of the reply is, once its body is decoded.
enum class CommandKind : uint8_t {
    Stolen,
    CloseIncident,
    CloseStolen,
    SetConfig,
    Ota,
    Refused,   // Unknown, or its body is not valid: refused in its place.
};

// One command of a reply as the reply reader decodes it: a known command with
// its data, or a refusal in its place. Core types only -- the command
// processor sees no bytes of the wire. The bytes and the path a SetConfig or an
// Ota points to stay valid only until the next command is decoded.
class DecodedCommand {
public:
    static DecodedCommand stolen() { return DecodedCommand(CommandKind::Stolen); }
    static DecodedCommand closeIncident(IncidentId incident)
    {
        DecodedCommand c(CommandKind::CloseIncident);
        c.incident_ = incident;
        return c;
    }
    static DecodedCommand closeStolen(IncidentId incident)
    {
        DecodedCommand c(CommandKind::CloseStolen);
        c.incident_ = incident;
        return c;
    }
    static DecodedCommand setConfig(std::span<const uint8_t> config, const ConfigHash& hash)
    {
        DecodedCommand c(CommandKind::SetConfig);
        c.config_ = config;
        c.configHash_ = hash;
        return c;
    }
    static DecodedCommand ota(uint64_t limitUs, std::string_view imagePath)
    {
        DecodedCommand c(CommandKind::Ota);
        c.limitUs_ = limitUs;
        c.imagePath_ = imagePath;
        return c;
    }
    static DecodedCommand refused(const CommandRefusal& refusal)
    {
        DecodedCommand c(CommandKind::Refused);
        c.refusal_ = refusal;
        return c;
    }

    CommandKind kind() const { return kind_; }

    // The incident a close command names.
    IncidentId incident() const
    {
        assert(kind_ == CommandKind::CloseIncident || kind_ == CommandKind::CloseStolen);
        return incident_;
    }
    std::span<const uint8_t> config() const
    {
        assert(kind_ == CommandKind::SetConfig);
        return config_;
    }
    const ConfigHash& configHash() const
    {
        assert(kind_ == CommandKind::SetConfig);
        return configHash_;
    }
    uint64_t limitUs() const
    {
        assert(kind_ == CommandKind::Ota);
        return limitUs_;
    }
    std::string_view imagePath() const
    {
        assert(kind_ == CommandKind::Ota);
        return imagePath_;
    }
    const CommandRefusal& refusal() const
    {
        assert(kind_ == CommandKind::Refused);
        return refusal_;
    }

private:
    explicit DecodedCommand(CommandKind kind) : kind_(kind) {}

    CommandKind              kind_;
    IncidentId               incident_ = 0;
    std::span<const uint8_t> config_;
    ConfigHash               configHash_{};
    uint64_t                 limitUs_ = 0;
    std::string_view         imagePath_;
    CommandRefusal           refusal_{};
};

} // namespace ubisum
