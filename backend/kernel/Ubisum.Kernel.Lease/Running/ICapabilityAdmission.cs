namespace Ubisum.Kernel.Lease;

/// <summary>
/// A capability's gate in this process, as its callers see it (Kernel spec 4.11, the gate; the author, 22.12): two
/// questions, asked at each use, never kept.
/// <list type="table">
/// <listheader><term>The gate</term><description><see cref="IsOpen"/>; <see cref="WaitAsync"/></description></listheader>
/// <item><term>not yet open</term><description>no; waits</description></item>
/// <item><term>open</term><description>yes; at once</description></item>
/// <item><term>closed at the stop</term><description>no; at once: the work begun may still read, the lease is still held</description></item>
/// <item><term>the lease lost</term><description>no; throws</description></item>
/// <item><term>stopped before it opened</term><description>no; throws</description></item>
/// </list>
/// Resolved as <see cref="ICapabilityAdmission{TStore}"/>, never as this: a host may carry several capabilities.
/// </summary>
public interface ICapabilityAdmission
{
    /// <summary>May new work start? The work that passed is not counted: its own service's stop waits for it (10.4).</summary>
    bool IsOpen { get; }

    /// <summary>
    /// May one read? Completes once the gate has opened; when it already has, at once and without an allocation, whatever
    /// <paramref name="cancellationToken"/> says. The caller bounds the wait (5.3).
    /// </summary>
    /// <exception cref="CapabilityNotAdmittedException">The lease is lost, or the process stopped before the gate opened.</exception>
    /// <exception cref="OperationCanceledException">Cancelled while it waited.</exception>
    Task WaitAsync(CancellationToken cancellationToken);
}

/// <summary>
/// The gate of the capability whose store is <typeparamref name="TStore"/>: how a caller finds its own capability's gate
/// (the author, 22.12). The host's <c>AddCapability</c> registers it.
/// </summary>
/// <typeparam name="TStore">The capability's store's marker: <c>IIncidentStore</c>.</typeparam>
public interface ICapabilityAdmission<TStore> : ICapabilityAdmission
    where TStore : class;
