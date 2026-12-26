using FluentValidation;
using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Gateway.Host;

/// <summary>
/// The check of a reply before it is signed, by the device's own rules (HLD 6.6); pure. A bad server time and a bad
/// <c>fault_ack</c> are left out and the rest is signed; a bad core means that nothing is. The commands come with
/// slice 4. A host makes one at its start: the constructor throws if the .proto holds a bound that nobody checks.
/// </summary>
internal sealed class ReplyCheck
{
    private readonly ServerTimeValidator _serverTimeValidator = new();
    private readonly FaultAckValidator _faultAckValidator;
    private readonly ReplyCoreValidator _coreValidator;

    public ReplyCheck()
    {
        var sizes = new ProtoSizeValidator(Reply.Descriptor);
        _faultAckValidator = new FaultAckValidator(sizes);
        _coreValidator = new ReplyCoreValidator(sizes);
    }

    public ReplyVerdict BeforeSigning(Reply reply)
    {
        var (sound, leftOut) = LeaveOutBadParts(reply);
        var causes = ValidateReply(_coreValidator, sound);
        return causes.Count > 0
            ? new ReplyVerdict.DoNotSign(causes)
            : new ReplyVerdict.Sign(sound, leftOut);
    }

    /// <summary>The caller's reply stays as it was: the parts are taken out of a copy.</summary>
    private (Reply Sound, IReadOnlyList<ReplyViolation> LeftOut) LeaveOutBadParts(Reply reply)
    {
        var sound = reply.Clone();
        var serverTimeViolations = ValidateReply(_serverTimeValidator, reply);
        if (serverTimeViolations.Count > 0)
        {
            sound.ClearServerTimeUnixS();
        }

        var faultAckViolations = ValidateReply(_faultAckValidator, reply);
        if (faultAckViolations.Count > 0)
        {
            sound.FaultAck = null;
        }

        return (sound, [.. serverTimeViolations, .. faultAckViolations]);
    }

    private static IReadOnlyList<ReplyViolation> ValidateReply(
        IValidator<Reply> validator,
        Reply reply)
    {
        var failures = validator.Validate(reply).Errors;
        return
        [
            .. failures.Select(failure =>
                new ReplyViolation(failure.PropertyName, failure.ErrorMessage)),
        ];
    }
}
