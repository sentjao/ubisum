namespace Ubisum.Kernel.Lease;

/// <summary>
/// The start's decisions on the generation (Kernel spec 4.11, "The generation", items 2 and 4). Pure.
/// <see cref="FindForeignRevision"/> runs before any registration, in every capability; <see cref="FindRefusal"/> on
/// what the registration read back. Made without the lock: it only keeps a wrong revision from becoming ready — the
/// check under the lock (<see cref="RoundDecision"/>) decides.
/// </summary>
public static class Registration
{
    /// <summary>
    /// A revision created outside our Bicep carries our <c>KERNEL_REVISION</c> but the platform's other name: it
    /// fails at once, whatever the order of starts, having registered nothing anywhere. The names are compared for
    /// equality only; the order comes from the stamp alone. Null when the names agree.
    /// </summary>
    public static string? FindForeignRevision(OwnGeneration own) =>
        own.PlatformRevision == own.Revision
            ? null
            : $"this revision is {own.PlatformRevision}, not {own.Revision} (KERNEL_REVISION): a revision created " +
              "outside our Bicep; it registers nothing and never becomes ready";

    /// <summary>
    /// Why the start is refused, or null when it goes on: the stamp registered to another revision, or older than the
    /// current generation (an old revision activated again, ARM's rollback-on-error, a frozen parameter).
    /// </summary>
    /// <param name="own">The replica's generation.</param>
    /// <param name="registeredRevision">The revision its stamp's row names, read back after the insert.</param>
    /// <param name="current">The current generation, if any.</param>
    public static string? FindRefusal(OwnGeneration own, string registeredRevision, CurrentGeneration? current)
    {
        if (registeredRevision != own.Revision)
        {
            return $"the stamp {own.Stamp} is registered to the revision {registeredRevision}, not to {own.Revision}";
        }

        if (current is not null && own.Stamp < current.Stamp)
        {
            return $"the stamp {own.Stamp} is older than the current generation {current.Stamp}";
        }

        return null;
    }
}
