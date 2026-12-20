namespace Ubisum.Kernel.Lease;

/// <summary>
/// The start's decisions on the generation (Kernel spec 4.11, "The generation", items 2 and 4; 11.1). Pure.
/// <see cref="FindForeignRevision"/> runs before any registration, in every capability; <see cref="FindRefusal"/> on
/// what the registration read back; <see cref="FindNewerGeneration"/> on what the migration lock's holder re-reads. Made without the lock: it only keeps a wrong revision from becoming ready — the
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

    /// <summary>
    /// Why the start changes nothing in the schema, or null when it may: under the migration lock, a newer generation
    /// recorded current (Kernel spec 11.1, the re-read; kernel review 5, item 4; the author, 20.12) — it was registered
    /// and activated while this start waited, so this replica is already stale and its model is older than the
    /// database's. Null when there is no current generation, an older one, or this replica's own stamp (a second
    /// replica, a restart after the activation). Shared by the start's migration, post-lease step 0 and the guarded
    /// drop script.
    /// </summary>
    /// <param name="own">The replica's generation.</param>
    /// <param name="current">The current generation read under the migration lock, if any.</param>
    public static string? FindNewerGeneration(OwnGeneration own, CurrentGeneration? current) =>
        current is not null && current.Stamp > own.Stamp
            ? $"a newer generation is current ({current}): the stamp {own.Stamp} changes nothing in the schema"
            : null;
}
