using System.Text;

namespace Ubisum.Spike.Lease.Scenarios;

/// <summary>
/// Every report of every replica of one scenario, in the order made: what a test waits for and asserts, and the
/// merged timeline it prints for the reader.
/// </summary>
public sealed class Timeline
{
    private readonly Lock _gate = new();
    private readonly List<ReplicaEvent> _reports = [];
    private TaskCompletionSource _changed = NewSignal();

    public void Add(ReplicaEvent report)
    {
        TaskCompletionSource changed;
        lock (_gate)
        {
            _reports.Add(report);
            changed = _changed;
            _changed = NewSignal();
        }

        changed.SetResult();
    }

    public IReadOnlyList<ReplicaEvent> Reports
    {
        get
        {
            lock (_gate)
            {
                return [.. _reports];
            }
        }
    }

    /// <summary>The first report that matches, waited for at most <paramref name="within"/>.</summary>
    public async Task<ReplicaEvent> WaitForAsync(Func<ReplicaEvent, bool> match, TimeSpan within, string what)
    {
        using var deadline = new CancellationTokenSource(within);
        while (true)
        {
            Task changed;
            lock (_gate)
            {
                var found = _reports.FirstOrDefault(match);
                if (found is not null)
                {
                    return found;
                }

                changed = _changed.Task;
            }

            try
            {
                await changed.WaitAsync(deadline.Token);
            }
            catch (OperationCanceledException)
            {
                throw new TimeoutException($"{what}: not reported within {within.TotalSeconds:0.#} s\n{Print()}");
            }
        }
    }

    /// <summary>Waits <paramref name="during"/>, then asserts that nothing matching was reported.</summary>
    public async Task AssertNothingDuringAsync(Func<ReplicaEvent, bool> match, TimeSpan during, string what)
    {
        await Task.Delay(during, CancellationToken.None);
        if (Reports.FirstOrDefault(match) is { } found)
        {
            Assert.Fail($"{what}: reported at {found.At:HH:mm:ss.fff}\n{Print()}");
        }
    }

    /// <summary>The merged timeline: each report with its offset from the first one.</summary>
    public string Print()
    {
        var reports = Reports;
        if (reports.Count == 0)
        {
            return "(no reports)";
        }

        var start = reports[0].At;
        var text = new StringBuilder();
        foreach (var report in reports)
        {
            text.AppendLine($"+{(report.At - start).TotalMilliseconds,8:0} ms  {Journal.Format(report)}");
        }

        return text.ToString();
    }

    private static TaskCompletionSource NewSignal() => new(TaskCreationOptions.RunContinuationsAsynchronously);
}
