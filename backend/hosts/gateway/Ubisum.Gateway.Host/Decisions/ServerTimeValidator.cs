using FluentValidation;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.Gateway.Host;

/// <summary>
/// The server's time, from which the device sets its clock (HLD 6.6, 6.9). A time that is not set reads as 0, so it is
/// below the floor too.
/// </summary>
internal sealed class ServerTimeValidator : AbstractValidator<Reply>
{
    /// <summary>2026-01-01 00:00 UTC: the device takes no time before it, and neither do we.</summary>
    private const long _floorUnixS = 1767225600;

    public ServerTimeValidator()
    {
        RuleFor(reply => reply.ServerTimeUnixS)
            .GreaterThanOrEqualTo(_floorUnixS)
            .OverridePropertyName("server_time_unix_s")
            .WithMessage("missing or before 2026-01-01");
    }
}
