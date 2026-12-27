namespace Ubisum.DeviceConnectivity;

/// <summary>
/// The item numbers (<c>seq</c>) processed for a device, kept for ever: they tell a new item from a repeated one
/// (HLD 6.8). They are ranges in one array, as pairs "first, last" in rising order, both ends included: 1 to 5, 8 and
/// 12 are <c>1, 5, 8, 8, 12, 12</c>. Only this class knows the order of the pairs.
/// </summary>
public static class ProcessedSeqs
{
    /// <summary>
    /// The numbers never processed before, each once, in the order of the input: only their items are processed.
    /// </summary>
    public static long[] FindNew(long[] existingRanges, long[] input)
    {
        var ranges = ToPairs(existingRanges);

        return input
            .Distinct()
            .Where(item => !ranges.Any(range => range[0] <= item && item <= range[1]))
            .ToArray();
    }

    /// <summary>
    /// The ranges with the input's numbers among them, repeated ones too. Ranges that touch are joined: 1 to 5 and 8,
    /// then 6 and 7, give 1 to 8. The existing array is not changed.
    /// </summary>
    public static long[] BuildRanges(long[] existingRanges, long[] input)
    {
        var sorted = ToPairs(existingRanges)
            .Concat(input.Select(item => new[] { item, item }))
            .OrderBy(range => range[0]);

        var ranges = new List<long[]>();

        foreach (var range in sorted)
        {
            var last = ranges.LastOrDefault();

            if (last != null && range[0] <= last[1] + 1)
                last[1] = Math.Max(last[1], range[1]);
            else
                ranges.Add(range);
        }

        return ranges.SelectMany(range => range).ToArray();
    }

    private static long[][] ToPairs(long[] ranges)
    {
        if (ranges.Length % 2 != 0 || !ranges.SequenceEqual(ranges.Order()))
            throw new ArgumentException("Not pairs \"first, last\" in rising order.", nameof(ranges));

        return ranges.Chunk(2).ToArray();
    }
}
