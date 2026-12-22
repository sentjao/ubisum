namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The gate (Kernel spec 4.11, the gate; the author, 22.12), state by state: may new work start
/// (<see cref="ICapabilityAdmission.IsOpen"/>), may one read (<see cref="ICapabilityAdmission.WaitAsync"/>). The lost
/// lease is its own token, cancelled as the heartbeat cancels it. In a host: Hosting's tests.
/// </summary>
public sealed class CapabilityAdmissionTests : IDisposable
{
    private readonly CapabilityAdmission _gate = new("incident");
    private readonly CancellationTokenSource _lease = new();

    private static CancellationToken Caller => TestContext.Current.CancellationToken;

    public void Dispose() => _lease.Dispose();

    [Fact]
    public void Not_yet_open_it_starts_no_work_and_a_reader_waits()
    {
        var reader = _gate.WaitAsync(Caller);

        Assert.False(_gate.IsOpen);
        Assert.False(reader.IsCompleted);
    }

    [Fact]
    public async Task A_waiting_reader_can_be_cancelled_and_the_gate_still_opens_for_the_others()
    {
        using var impatient = new CancellationTokenSource();
        var cancelled = _gate.WaitAsync(impatient.Token);
        var patient = _gate.WaitAsync(Caller);

        await impatient.CancelAsync();
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => cancelled);
        Assert.False(patient.IsCompleted);

        _gate.Open(_lease.Token);
        await patient.Bounded();
    }

    [Fact]
    public async Task Opened_it_starts_work_and_lets_every_waiting_reader_through()
    {
        var readers = Enumerable.Range(0, 5).Select(_ => _gate.WaitAsync(Caller)).ToList();

        _gate.Open(_lease.Token);

        Assert.True(_gate.IsOpen);
        await Task.WhenAll(readers).Bounded();
    }

    [Fact]
    public void Open_it_lets_a_reader_through_at_once_on_the_one_completed_task()
    {
        _gate.Open(_lease.Token);

        var first = _gate.WaitAsync(Caller);

        Assert.True(first.IsCompletedSuccessfully);
        Assert.Same(first, _gate.WaitAsync(Caller));   // no task of its own: the normal case allocates nothing (4.11)
    }

    [Fact]
    public void Open_it_does_not_look_at_the_callers_cancellation()
    {
        _gate.Open(_lease.Token);

        Assert.True(_gate.WaitAsync(new CancellationToken(canceled: true)).IsCompletedSuccessfully);
    }

    [Fact]
    public void Closed_at_the_stop_it_starts_no_work_and_the_work_begun_still_reads()
    {
        _gate.Open(_lease.Token);

        _gate.Close();

        Assert.False(_gate.IsOpen);
        Assert.True(_gate.WaitAsync(Caller).IsCompletedSuccessfully);
    }

    [Fact]
    public async Task The_lost_lease_closes_the_open_gate_by_itself_and_a_reader_is_refused()
    {
        _gate.Open(_lease.Token);

        await _lease.CancelAsync();

        Assert.False(_gate.IsOpen);
        await AssertRefusedAsync("incident: the lease is lost; this process no longer reads the capability's data");
    }

    [Fact]
    public async Task The_lease_lost_during_the_stop_refuses_the_work_begun_too()
    {
        _gate.Open(_lease.Token);
        _gate.Close();

        await _lease.CancelAsync();

        Assert.False(_gate.IsOpen);
        await AssertRefusedAsync("incident: the lease is lost; this process no longer reads the capability's data");
    }

    [Fact]
    public async Task Opened_on_a_lease_already_lost_it_starts_no_work_and_refuses_the_waiting_reader()
    {
        var reader = _gate.WaitAsync(Caller);
        await _lease.CancelAsync();

        _gate.Open(_lease.Token);

        Assert.False(_gate.IsOpen);
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => reader.Bounded());
    }

    [Fact]
    public async Task Stopped_before_it_opened_it_refuses_the_waiting_readers_and_the_later_ones()
    {
        var waiting = _gate.WaitAsync(Caller);

        _gate.Close();

        Assert.False(_gate.IsOpen);
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => waiting.Bounded());
        await AssertRefusedAsync("incident: the process stopped before the capability was admitted in it");
    }

    [Fact]
    public async Task Stopped_before_it_opened_it_never_opens()
    {
        _gate.Close();

        _gate.Open(_lease.Token);

        Assert.False(_gate.IsOpen);
        await AssertRefusedAsync("incident: the process stopped before the capability was admitted in it");
    }

    [Fact]
    public void Closed_it_never_reopens()
    {
        _gate.Open(_lease.Token);
        _gate.Close();

        _gate.Open(_lease.Token);

        Assert.False(_gate.IsOpen);
        Assert.True(_gate.WaitAsync(Caller).IsCompletedSuccessfully);
    }

    [Fact]
    public async Task Closed_twice_it_stays_as_the_first_close_left_it()
    {
        var neverOpened = new CapabilityAdmission("device");
        _gate.Open(_lease.Token);

        foreach (var gate in new[] { _gate, neverOpened })
        {
            gate.Close();
            gate.Close();
        }

        Assert.True(_gate.WaitAsync(Caller).IsCompletedSuccessfully);
        await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => neverOpened.WaitAsync(Caller).Bounded());
    }

    [Fact]
    public async Task Opened_twice_it_keeps_the_first_lease()
    {
        using var second = new CancellationTokenSource();
        _gate.Open(_lease.Token);
        _gate.Open(second.Token);

        await second.CancelAsync();
        Assert.True(_gate.IsOpen);

        await _lease.CancelAsync();
        Assert.False(_gate.IsOpen);
    }

    [Fact]
    public async Task Opened_and_closed_at_the_same_moment_it_ends_closed_and_leaves_no_reader_waiting()
    {
        for (var round = 0; round < 500; round++)
        {
            var gate = new CapabilityAdmission("incident");
            var reader = gate.WaitAsync(Caller);

            Parallel.Invoke(() => gate.Open(_lease.Token), gate.Close);

            Assert.False(gate.IsOpen);
            var later = await Record.ExceptionAsync(() => gate.WaitAsync(Caller).Bounded());
            Assert.True(later is null or CapabilityNotAdmittedException);   // which of the two came first
            var waited = await Record.ExceptionAsync(() => reader.Bounded());
            Assert.Equal(later?.GetType(), waited?.GetType());
        }
    }

    private async Task AssertRefusedAsync(string message)
    {
        var refused = await Assert.ThrowsAsync<CapabilityNotAdmittedException>(() => _gate.WaitAsync(Caller).Bounded());
        Assert.Equal(message, refused.Message);
    }
}
