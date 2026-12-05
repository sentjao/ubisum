using System.Globalization;
using System.Runtime.CompilerServices;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// Every <c>Id</c> is computed by the server (Kernel spec 2.4), a <see cref="MessageId"/>: a UUIDv5 of one namespace per <see cref="OriginKind"/>
/// and a name of the input's parts joined by <c>|</c> (2.5). A wire contract: a namespace and the way its name is
/// composed never change, and the vectors in the tests' <c>Samples/ids.v1.json</c> are never edited.
/// </summary>
public static class Ids
{
    private const char Separator = '|';

    private static readonly Guid DeviceBatchNamespace = new("b194750e-059b-4f0f-ac35-46eea3f4c6a9");
    private static readonly Guid DeviceItemNamespace = new("80d4bafc-1a0b-44d9-bdf2-ea37375f0e93");
    private static readonly Guid DeviceFactsNamespace = new("d28340a5-b5a2-4564-9f9b-e017799e8f8a");
    private static readonly Guid OwnerActionNamespace = new("bd8b63ad-3321-4c0a-bbb4-a55db8cfb898");
    private static readonly Guid FirstSignInNamespace = new("51035e33-6824-4e29-9d10-318e8c039830");
    private static readonly Guid TimerFireNamespace = new("7038c038-28ba-4658-84a0-90a96664a03c");
    private static readonly Guid DerivedNamespace = new("37a911a6-275b-49ec-a047-c42b09552ab5");

    /// <summary>A device batch, the root of its flows (4.10): device, <c>batchId</c>.</summary>
    public static MessageId DeviceBatch(Guid deviceId, uint batchId) =>
        MessageId.Create(DeviceBatchNamespace, BuildName(Canonical(deviceId), Canonical(batchId)));

    /// <summary>One item of a device batch: device, <c>seq</c> (never reset — HLD 6.8).</summary>
    public static MessageId DeviceItem(Guid deviceId, uint seq) =>
        MessageId.Create(DeviceItemNamespace, BuildName(Canonical(deviceId), Canonical(seq)));

    /// <summary>A batch's facts for one recipient (HLD 7.7): device, <c>batchId</c>, message type, group key (may be empty).</summary>
    public static MessageId DeviceFacts(Guid deviceId, uint batchId, string type, string groupKey) =>
        MessageId.Create(DeviceFactsNamespace, BuildName(Canonical(deviceId), Canonical(batchId), Canonical(type), Canonical(groupKey)));

    /// <summary>An owner's tap: the person, the app's idempotency key — an input of the hash, never the <c>Id</c>.</summary>
    public static MessageId OwnerAction(Guid personId, string key) =>
        MessageId.Create(OwnerActionNamespace, BuildName(Canonical(personId), Canonical(key)));

    /// <summary>A first sign-in (kernel review 1, item 16): the token's issuer and UID; two first requests get one <c>Id</c>.</summary>
    /// <exception cref="ArgumentException">The issuer or the UID is empty — never a real login.</exception>
    public static MessageId FirstSignIn(string issuer, string uid)
    {
        ArgumentException.ThrowIfNullOrEmpty(issuer);
        ArgumentException.ThrowIfNullOrEmpty(uid);
        return MessageId.Create(FirstSignInNamespace, BuildName(Canonical(issuer), Canonical(uid)));
    }

    /// <summary>A timer's fire: the timer's <c>Id</c>, new at every setting (2.7).</summary>
    public static MessageId TimerFire(Guid timerId) =>
        MessageId.Create(TimerFireNamespace, BuildName(Canonical(timerId)));

    /// <summary>
    /// A message a decision emits (2.6): the input's <c>Id</c>, the emitting capability, the contract type's full name
    /// (or the role <c>parked</c>, 4.9), the ordinal among the decision's outputs of that type.
    /// </summary>
    /// <exception cref="ArgumentOutOfRangeException"><paramref name="ordinal"/> is negative.</exception>
    public static MessageId Derived(MessageId inputId, string capability, string contractName, int ordinal) =>
        MessageId.Create(DerivedNamespace, BuildName(Canonical(inputId), Canonical(capability), Canonical(contractName), Canonical(ordinal)));

    /// <summary>The namespace of a kind; for the tests, which pin each one by the vectors.</summary>
    internal static Guid NamespaceOf(OriginKind kind) => kind switch
    {
        OriginKind.DeviceBatch => DeviceBatchNamespace,
        OriginKind.DeviceItem => DeviceItemNamespace,
        OriginKind.DeviceFacts => DeviceFactsNamespace,
        OriginKind.OwnerAction => OwnerActionNamespace,
        OriginKind.FirstSignIn => FirstSignInNamespace,
        OriginKind.TimerFire => TimerFireNamespace,
        OriginKind.Derived => DerivedNamespace,
        _ => throw new ArgumentOutOfRangeException(nameof(kind), kind, "This kind has no namespace."),
    };

    private static string BuildName(params ReadOnlySpan<string> parts) => string.Join(Separator, parts);

    /// <summary>A GUID: the <c>D</c> format, lower case.</summary>
    private static string Canonical(Guid value) => value.ToString("D");

    /// <summary>An input's <c>Id</c>: as a GUID.</summary>
    private static string Canonical(MessageId value) => Canonical(value.Value);

    /// <summary>A number: decimal, without leading zeros.</summary>
    private static string Canonical(uint value) => value.ToString(CultureInfo.InvariantCulture);

    private static string Canonical(int ordinal, [CallerArgumentExpression(nameof(ordinal))] string? parameter = null)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(ordinal, parameter);
        return ordinal.ToString(CultureInfo.InvariantCulture);
    }

    /// <summary>A string: as is, first <c>\</c> → <c>\\</c>, then <c>|</c> → <c>\|</c> — every name reads back one way.</summary>
    private static string Canonical(string value, [CallerArgumentExpression(nameof(value))] string? parameter = null)
    {
        ArgumentNullException.ThrowIfNull(value, parameter);
        return value.Replace(@"\", @"\\", StringComparison.Ordinal).Replace("|", @"\|", StringComparison.Ordinal);
    }
}
