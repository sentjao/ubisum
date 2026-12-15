namespace Ubisum.Kernel.Lease;

/// <summary>
/// One look at <c>pg_locks</c> from the lease's connection: the backend the connection reached and the modes that
/// backend holds on the lease's key, as <c>pg_locks</c> names them.
/// </summary>
public sealed record LeaseObservation(int Backend, IReadOnlyList<string> Modes);
