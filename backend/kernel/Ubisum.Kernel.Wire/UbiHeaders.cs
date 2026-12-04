namespace Ubisum.Kernel.Wire;

/// <summary>
/// The names of our own headers, the same on Wolverine messages and on internal HTTP calls (Kernel spec 2.8, paths 1
/// and 3). A name changes only expand -> contract, with a major version (1.4). The value formats are
/// <see cref="UbiHeaderValues"/>.
/// </summary>
public static class UbiHeaders
{
    /// <summary>The message's <c>Id</c>, GUID <c>D</c>.</summary>
    public const string MessageId = "ubi-message-id";

    /// <summary>The chain's <c>CorrelationId</c>, GUID <c>D</c>.</summary>
    public const string CorrelationId = "ubi-correlation-id";

    /// <summary>The <c>Id</c> of the message that caused this one, GUID <c>D</c>.</summary>
    public const string CausationId = "ubi-causation-id";

    /// <summary>When the input arrived — the decision's "now": ISO 8601 UTC, milliseconds, <c>Z</c>.</summary>
    public const string ReceivedAt = "ubi-received-at";

    /// <summary>Who did it (2.3): <c>person:&lt;guid&gt;</c> … <c>system</c>.</summary>
    public const string Actor = "ubi-actor";

    /// <summary>The message's version number, an integer from 1 (6.6).</summary>
    public const string ContractVersion = "ubi-contract-version";

    /// <summary>Owner actions only: SHA-256 of the app's request body, lowercase hex (4.5).</summary>
    public const string RequestHash = "ubi-request-hash";
}
