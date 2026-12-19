namespace Ubisum.Kernel.Lease;

/// <summary>
/// The Kernel's advisory-lock keys, frozen like the wire (Kernel spec 4.11, the lease, item 2; 11.1; the author,
/// 15.12). The same in every capability's database: advisory locks are per database. The high word is neither
/// <c>0</c> nor <c>0xFFFFFFFF</c>, so no library's <c>int</c> key (Wolverine's, Marten's <c>ApplyChangesLockId</c>)
/// widened to <c>bigint</c> can meet them, whatever its value. In <c>pg_locks</c>: <c>classid</c> the high word,
/// <c>objid</c> the low, <c>objsubid</c> 1.
/// </summary>
public static class AdvisoryLockKeys
{
    /// <summary>The processing lease: "UBISLEAS" in ASCII. The reaper's SQL holds it too.</summary>
    public const long Lease = 0x5542_4953_4C45_4153;

    /// <summary>The start's migration and the roles step's step 0: "UBISMIGR" in ASCII.</summary>
    public const long Migration = 0x5542_4953_4D49_4752;
}
