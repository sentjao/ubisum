namespace Ubisum.Kernel.Lease;

/// <summary>
/// A capability's gate in this process (Kernel spec 4.11, the gate; the author, 22.12): opened once, by the lease's run
/// right after the admission; closed once, by the host's stop, before any service's; never reopened. The lost lease
/// closes it by itself: the gate opens on the lease's own token and asks it at each question, so nobody has to tell it.
/// Its callers see only <see cref="ICapabilityAdmission{TStore}"/>; <see cref="Open"/> and <see cref="Close"/> are the
/// host's.
/// </summary>
/// <param name="capability">The capability's name, for the refusals.</param>
public class CapabilityAdmission(string capability) : ICapabilityAdmission
{
    // The lease's run opens and the host's stop closes, on two threads: each change looks and writes as one step.
    private readonly Lock _changes = new();

    // Completed by the first change, whichever it is; a waiter then looks at the state itself.
    private readonly TaskCompletionSource _changed = new(TaskCreationOptions.RunContinuationsAsynchronously);

    // Written before the state that makes it readable; the state is volatile, so whoever sees Open sees it too.
    private CancellationToken _leaseLost;
    private volatile GateState _state = GateState.NotYetOpen;

    /// <inheritdoc/>
    public bool IsOpen => _state == GateState.Open && !_leaseLost.IsCancellationRequested;

    /// <inheritdoc/>
    public async Task WaitAsync(CancellationToken cancellationToken)
    {
        if (_state == GateState.NotYetOpen)
        {
            await _changed.Task.WaitAsync(cancellationToken);
        }

        ThrowIfNoLongerReadable();
    }

    /// <summary>The replica is admitted: the gate opens. After <see cref="Close"/> it does nothing: the host is stopping.</summary>
    /// <param name="leaseLost">The admitted lease's <see cref="AdmittedLease.LeaseLost"/>.</param>
    public void Open(CancellationToken leaseLost)
    {
        lock (_changes)
        {
            if (_state != GateState.NotYetOpen)
            {
                return;
            }

            _leaseLost = leaseLost;
            _state = GateState.Open;
        }

        _changed.TrySetResult();
    }

    /// <summary>The host stops: no new work, and whoever waits for a gate that never opened is refused. Again, nothing.</summary>
    public void Close()
    {
        lock (_changes)
        {
            _state = _state switch
            {
                GateState.NotYetOpen => GateState.NeverOpened,
                GateState.Open => GateState.Closed,
                var closed => closed,
            };
        }

        _changed.TrySetResult();
    }

    private void ThrowIfNoLongerReadable()
    {
        if (_state == GateState.NeverOpened)
        {
            throw new CapabilityNotAdmittedException($"{capability}: the process stopped before the capability was admitted in it");
        }

        if (_leaseLost.IsCancellationRequested)
        {
            throw new CapabilityNotAdmittedException($"{capability}: the lease is lost; this process no longer reads the capability's data");
        }
    }
}

/// <summary>The gate of the capability whose store is <typeparamref name="TStore"/>, as DI knows it.</summary>
/// <typeparam name="TStore">The capability's store's marker: <c>IIncidentStore</c>.</typeparam>
/// <param name="capability">The capability's name, for the refusals.</param>
public sealed class CapabilityAdmission<TStore>(string capability) : CapabilityAdmission(capability), ICapabilityAdmission<TStore>
    where TStore : class;
