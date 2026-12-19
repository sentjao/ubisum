namespace Ubisum.Kernel.Lease.Tests;

/// <summary>Three generations' stamps (KERNEL_GENERATION, <c>yyyyMMddTHHmmssfffffffZ</c>) in their order.</summary>
internal static class Stamps
{
    public const string OlderText = "20261215T0700000000000Z";
    public const string OwnText = "20261216T0700000000000Z";
    public const string NewerText = "20261217T0700000000000Z";

    public static readonly GenerationStamp Older = GenerationStamp.Parse(OlderText);
    public static readonly GenerationStamp Own = GenerationStamp.Parse(OwnText);
    public static readonly GenerationStamp Newer = GenerationStamp.Parse(NewerText);
}
