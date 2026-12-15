namespace Ubisum.Kernel.Lease;

/// <summary>The lock a replica holds on the lease's key: exclusive while it activates, shared once admitted (4.11).</summary>
public enum LeaseMode
{
    Exclusive = 1,
    Shared = 2,
}
