namespace Ubisum.Kernel.Lease.Tests;

/// <summary>A jitter that always draws the same value, so that a pause's length can be asserted.</summary>
internal sealed class FixedJitter(int milliseconds) : Random
{
    public override int Next(int minValue, int maxValue)
    {
        Assert.InRange(milliseconds, minValue, maxValue - 1);
        return milliseconds;
    }
}
