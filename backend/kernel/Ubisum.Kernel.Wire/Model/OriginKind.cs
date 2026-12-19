namespace Ubisum.Kernel.Wire;

/// <summary>
/// The kinds of origin of an <c>Id</c> (Kernel spec 2.4), each with its own UUIDv5 namespace in <see cref="Ids"/>.
/// Only the namespace enters the hash, never this enum's number, so renumbering it never changes an <c>Id</c> (2.5).
/// Stored nowhere: an <c>Id</c> cannot be turned back into its kind, and the processed table's <c>input_type</c> tells
/// it to people reading (4.5; the author, 19.12).
/// </summary>
public enum OriginKind
{
    /// <summary>No meaning (6.2); no namespace.</summary>
    Unknown = 0,

    /// <summary>A device batch, the root of its flows.</summary>
    DeviceBatch = 1,

    /// <summary>One item of a device batch.</summary>
    DeviceItem = 2,

    /// <summary>A batch's facts for one recipient.</summary>
    DeviceFacts = 3,

    /// <summary>An owner's tap in the app.</summary>
    OwnerAction = 4,

    /// <summary>A first sign-in: a verified login with no person yet.</summary>
    FirstSignIn = 5,

    /// <summary>A timer's fire.</summary>
    TimerFire = 6,

    /// <summary>A message a decision emits.</summary>
    Derived = 7,
}
