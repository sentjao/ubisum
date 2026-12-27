namespace Ubisum.DeviceConnectivity;

/// <summary>
/// The item numbers (<c>seq</c>) processed for a device, kept as ranges for ever: they tell a new item from a repeated
/// one (HLD 6.8). Pure; how the ranges are stored is not known here.
/// </summary>
public static class ProcessedSeqs
{
    /// <summary>Takes a batch: which of its numbers are new, and the processed ranges with them.</summary>
    /// <param name="processed">
    /// The device's ranges, in rising order and without overlaps; empty for a new device.
    /// </param>
    /// <param name="batch">The batch's numbers in any order; one that stands twice is taken once.</param>
    public static TakenSeqs Take(IReadOnlyList<SeqRange> processed, IEnumerable<uint> batch)
    {
        var newSeqs = batch
            .Distinct()
            .Where(seq => !IsProcessed(processed, seq))
            .ToList();

        return new TakenSeqs(newSeqs, Add(processed, newSeqs));
    }

    private static bool IsProcessed(IReadOnlyList<SeqRange> processed, uint seq) =>
        processed.Any(range => range.Contains(seq));

    private static List<SeqRange> Add(IReadOnlyList<SeqRange> processed, IReadOnlyList<uint> newSeqs)
    {
        var rising = newSeqs
            .Select(SeqRange.Of)
            .Concat(processed)
            .OrderBy(range => range.First);

        return JoinTouching(rising);
    }

    /// <summary>
    /// A range that begins right after the previous one continues it: 1 to 5, 6 and 8 give 1 to 6 and 8.
    /// </summary>
    private static List<SeqRange> JoinTouching(IEnumerable<SeqRange> rising)
    {
        var joined = new List<SeqRange>();

        foreach (var range in rising)
        {
            if (joined.Count > 0 && Touch(joined[^1], range))
                joined[^1] = joined[^1] with { Last = range.Last };
            else
                joined.Add(range);
        }

        return joined;
    }

    /// <summary>By the difference, since <c>Last + 1</c> would overflow at the highest number.</summary>
    private static bool Touch(SeqRange previous, SeqRange next) =>
        next.First - previous.Last == 1;
}
