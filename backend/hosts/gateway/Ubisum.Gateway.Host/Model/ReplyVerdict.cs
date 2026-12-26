using Ubisum.Device.Protocol.V1;

namespace Ubisum.Gateway.Host;

/// <summary>What the check before signing decided about a reply (HLD 6.6): exactly one of two.</summary>
internal abstract record ReplyVerdict
{
    private ReplyVerdict()
    {
    }

    /// <summary>The reply is sound, or it is once its bad parts are out: the device takes all that is left.</summary>
    /// <param name="Reply">The reply to sign, a copy without the parts that failed.</param>
    /// <param name="LeftOut">Why parts were left out; empty when the reply goes whole.</param>
    public sealed record Sign(Reply Reply, IReadOnlyList<ReplyViolation> LeftOut) : ReplyVerdict;

    /// <summary>The reply's core is broken, so the device would take none of it: nothing is signed.</summary>
    public sealed record DoNotSign(IReadOnlyList<ReplyViolation> Causes) : ReplyVerdict;
}
