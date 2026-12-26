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
    private readonly ServerTimeValidator _serverTime = new();
    private readonly FaultAckValidator _faultAck;
    private readonly ReplyCoreValidator _core;

    public ReplyCheck()
    {
        var sizes = new ProtoSizeValidator(Reply.Descriptor);
        _faultAck = new FaultAckValidator(sizes);
        _core = new ReplyCoreValidator(sizes);
    }

    public ReplyVerdict BeforeSigning(Reply reply)
    {
        var (sound, leftOut) = LeaveOutBadParts(reply);
        var causes = BrokenRules(_core, sound);
        return causes.Count > 0
            ? new ReplyVerdict.DoNotSign(causes)
            : new ReplyVerdict.Sign(sound, leftOut);
    }

    /// <summary>The caller's reply stays as it was: the parts are taken out of a copy.</summary>
    private (Reply Sound, IReadOnlyList<BrokenRule> LeftOut) LeaveOutBadParts(Reply reply)
    {
        var sound = reply.Clone();
        var inServerTime = BrokenRules(_serverTime, reply);
        if (inServerTime.Count > 0)
        {
            sound.ClearServerTimeUnixS();
        }

        var inFaultAck = BrokenRules(_faultAck, reply);
        if (inFaultAck.Count > 0)
        {
            sound.FaultAck = null;
        }

        return (sound, [.. inServerTime, .. inFaultAck]);
    }

    private static IReadOnlyList<BrokenRule> BrokenRules(IValidator<Reply> validator, Reply reply)
    {
        var failures = validator.Validate(reply).Errors;
        return
        [
            .. failures.Select(failure =>
                new BrokenRule(failure.PropertyName, failure.ErrorMessage)),
        ];
    }
}
