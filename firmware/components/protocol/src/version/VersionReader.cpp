#include "protocol/version/VersionReader.h"
#include "version_probe.pb.h"
#include <pb_decode.h>

namespace ubisum::version {

ProbedVersion VersionReader::read(std::span<const uint8_t> payload)
{
    ubisum_device_protocol_VersionProbe probe = ubisum_device_protocol_VersionProbe_init_zero;
    pb_istream_t stream = pb_istream_from_buffer(payload.data(), payload.size());
    if (!pb_decode(&stream, ubisum_device_protocol_VersionProbe_fields, &probe))
        return ProbedVersion{ProbedVersion::Kind::DoesNotDecode, 0};
    if (!probe.has_v)
        return ProbedVersion{ProbedVersion::Kind::NotSet, 0};
    return ProbedVersion{ProbedVersion::Kind::Set, probe.v};
}

} // namespace ubisum::version
