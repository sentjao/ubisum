namespace Ubisum.DeviceConnectivity.Tests;

public class ProcessedSeqsTests
{
    [Fact]
    public void ANewDevicesFirstBatchIsAllNew()
    {
        var taken = ProcessedSeqs.Take([], [1, 2, 3]);

        Assert.Equal([1, 2, 3], taken.New);
        Assert.Equal([new(1, 3)], taken.Processed);
    }

    [Fact]
    public void ASingleNumberIsARangeOfOne()
    {
        var taken = ProcessedSeqs.Take([new(1, 5)], [8]);

        Assert.Equal([8], taken.New);
        Assert.Equal([new(1, 5), new(8, 8)], taken.Processed);
    }

    [Fact]
    public void ARepeatedBatchChangesNothing()
    {
        SeqRange[] processed = [new(1, 5), new(8, 8), new(12, 14)];

        var taken = ProcessedSeqs.Take(processed, [1, 5, 8, 13]);

        Assert.Empty(taken.New);
        Assert.Equal(processed, taken.Processed);
    }

    [Fact]
    public void AnEmptyBatchChangesNothing()
    {
        SeqRange[] processed = [new(1, 5), new(8, 8)];

        var taken = ProcessedSeqs.Take(processed, []);

        Assert.Empty(taken.New);
        Assert.Equal(processed, taken.Processed);
    }

    [Fact]
    public void OfAPartlyRepeatedBatchOnlyTheRestIsNew()
    {
        var taken = ProcessedSeqs.Take([new(1, 5), new(8, 12)], [10, 11, 12, 13, 14]);

        Assert.Equal([13, 14], taken.New);
        Assert.Equal([new(1, 5), new(8, 14)], taken.Processed);
    }

    [Fact]
    public void AFilledHoleJoinsItsNeighbours()
    {
        var taken = ProcessedSeqs.Take([new(1, 5), new(8, 8)], [6, 7]);

        Assert.Equal([6, 7], taken.New);
        Assert.Equal([new(1, 8)], taken.Processed);
    }

    [Fact]
    public void AHoleFilledInPartStaysAHole()
    {
        var taken = ProcessedSeqs.Take([new(1, 5), new(10, 12)], [7]);

        Assert.Equal([7], taken.New);
        Assert.Equal([new(1, 5), new(7, 7), new(10, 12)], taken.Processed);
    }

    [Fact]
    public void ARangeGrowsAtItsBeginningToo()
    {
        var taken = ProcessedSeqs.Take([new(10, 12)], [9]);

        Assert.Equal([9], taken.New);
        Assert.Equal([new(9, 12)], taken.Processed);
    }

    /// <summary>After a chip reset the rest of a number block is skipped (HLD 6.8).</summary>
    [Fact]
    public void AJumpInTheNumbersLeavesAHole()
    {
        var taken = ProcessedSeqs.Take([new(1, 5)], [6, 17, 18]);

        Assert.Equal([6, 17, 18], taken.New);
        Assert.Equal([new(1, 6), new(17, 18)], taken.Processed);
    }

    /// <summary>An item kept long without a network arrives after much later ones.</summary>
    [Fact]
    public void AnOldNumberIsStillNew()
    {
        var taken = ProcessedSeqs.Take([new(100, 200)], [3]);

        Assert.Equal([3], taken.New);
        Assert.Equal([new(3, 3), new(100, 200)], taken.Processed);
    }

    [Fact]
    public void TheNewNumbersKeepTheBatchsOrderAndTheRangesRise()
    {
        var taken = ProcessedSeqs.Take([new(4, 5)], [9, 2, 7, 1, 8]);

        Assert.Equal([9, 2, 7, 1, 8], taken.New);
        Assert.Equal([new(1, 2), new(4, 5), new(7, 9)], taken.Processed);
    }

    [Fact]
    public void ANumberTwiceInABatchIsTakenOnce()
    {
        var taken = ProcessedSeqs.Take([new(1, 5)], [7, 6, 7]);

        Assert.Equal([7, 6], taken.New);
        Assert.Equal([new(1, 7)], taken.Processed);
    }

    [Fact]
    public void TheHighestNumberIsTakenAsAnyOther()
    {
        var taken = ProcessedSeqs.Take([new(1, 1), new(uint.MaxValue - 1, uint.MaxValue - 1)], [uint.MaxValue]);

        Assert.Equal([uint.MaxValue], taken.New);
        Assert.Equal([new(1, 1), new(uint.MaxValue - 1, uint.MaxValue)], taken.Processed);
    }

    /// <summary>
    /// Random batches, repeats among them, against a plain set of numbers: the same numbers are new, the ranges hold
    /// exactly the set, and between two ranges there is always a hole.
    /// </summary>
    [Fact]
    public void ManyBatchesAgreeWithAPlainSet()
    {
        var random = new Random(Seed: 90);
        var expected = new HashSet<uint>();
        IReadOnlyList<SeqRange> processed = [];

        for (var i = 0; i < 200; i++)
        {
            var batch = RandomBatch(random);
            var expectedNew = batch.Where(expected.Add).ToList();

            var taken = ProcessedSeqs.Take(processed, batch);

            Assert.Equal(expectedNew, taken.New);
            Assert.Equal(expected.Order(), taken.Processed.SelectMany(NumbersOf));
            AssertHolesBetween(taken.Processed);
            processed = taken.Processed;
        }
    }

    private static List<uint> RandomBatch(Random random) =>
        Enumerable
            .Range(0, random.Next(1, 12))
            .Select(_ => (uint)random.Next(1, 1000))
            .ToList();

    private static IEnumerable<uint> NumbersOf(SeqRange range)
    {
        for (var seq = range.First; seq <= range.Last; seq++)
            yield return seq;
    }

    private static void AssertHolesBetween(IReadOnlyList<SeqRange> ranges) =>
        Assert.All(
            ranges.Zip(ranges.Skip(1)),
            pair => Assert.True(pair.Second.First > pair.First.Last + 1));
}
