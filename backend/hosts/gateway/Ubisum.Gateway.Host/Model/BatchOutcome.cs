using Ubisum.Device.Protocol.V1;

namespace Ubisum.Gateway.Host;

/// <summary>
/// How a batch ended, as the device will hear it: exactly one of three (HLD 6.6, 6.7). Only an acknowledgement has
/// stored faults, so a refusal or a deferral with a <c>fault_ack</c> cannot be written.
/// </summary>
internal abstract record BatchOutcome
{
    private BatchOutcome()
    {
    }

    /// <summary>The batch is committed: the device deletes its items.</summary>
    /// <param name="StoredFaults">The fault report's lines we hold; null when there is nothing to acknowledge.</param>
    public sealed record Acknowledged(StoredFaults? StoredFaults = null) : BatchOutcome;

    /// <summary>The batch is refused whole: the device keeps its items until its next session (HLD 6.7).</summary>
    public sealed record Refused(BatchRefusalReason Reason) : BatchOutcome;

    /// <summary>
    /// The batch is stored but not processed yet, a handover in the Core: the device keeps its items and sends them
    /// again in a new batch (HLD 6.6, BF-33).
    /// </summary>
    /// <param name="RetryAfterSeconds">The device reads 0 as 5 s, and more than 15 s as 15 s.</param>
    public sealed record Deferred(uint RetryAfterSeconds) : BatchOutcome;
}
