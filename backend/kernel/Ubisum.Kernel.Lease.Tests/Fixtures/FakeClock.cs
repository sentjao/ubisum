using Microsoft.Extensions.Time.Testing;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>Drives code that waits on a <see cref="FakeTimeProvider"/> from another task.</summary>
internal static class FakeClock
{
    /// <summary>
    /// Advances the clock by <paramref name="step"/> until <paramref name="done"/> holds — again and again, since an
    /// advance made before the code under test starts its next wait is not seen by that wait. Fails after 10 s.
    /// </summary>
    public static async Task AdvanceUntilAsync(this FakeTimeProvider time, TimeSpan step, Func<bool> done)
    {
        var deadline = DateTime.UtcNow.AddSeconds(10);
        while (!done())
        {
            Assert.True(DateTime.UtcNow < deadline, "the awaited condition did not come within 10 s");
            time.Advance(step);
            await Task.Delay(TimeSpan.FromMilliseconds(20), TestContext.Current.CancellationToken);
        }
    }
}
