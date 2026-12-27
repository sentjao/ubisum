namespace Ubisum.DeviceConnectivity.Tests;

public class ProcessedSeqsTests
{
    [Fact]
    public void ANewDevicesFirstBatchIsAllNew() =>
        AssertTaken(existing: [], input: [1, 2, 3], expectedNew: [1, 2, 3], expectedRanges: [1, 3]);

    [Fact]
    public void ASingleNumberIsARangeOfOne() =>
        AssertTaken(existing: [1, 5], input: [8], expectedNew: [8], expectedRanges: [1, 5, 8, 8]);

    [Fact]
    public void ARepeatedBatchChangesNothing() =>
        AssertTaken(
            existing: [1, 5, 8, 8, 12, 14],
            input: [1, 5, 8, 13],
            expectedNew: [],
            expectedRanges: [1, 5, 8, 8, 12, 14]);

    [Fact]
    public void AnEmptyBatchChangesNothing() =>
        AssertTaken(existing: [1, 5, 8, 8], input: [], expectedNew: [], expectedRanges: [1, 5, 8, 8]);

    [Fact]
    public void OfAPartlyRepeatedBatchOnlyTheRestIsNew() =>
        AssertTaken(
            existing: [1, 5, 8, 12],
            input: [10, 11, 12, 13, 14],
            expectedNew: [13, 14],
            expectedRanges: [1, 5, 8, 14]);

    [Fact]
    public void AFilledHoleJoinsItsNeighbours() =>
        AssertTaken(existing: [1, 5, 8, 8], input: [6, 7], expectedNew: [6, 7], expectedRanges: [1, 8]);

    [Fact]
    public void AHoleFilledInPartStaysAHole() =>
        AssertTaken(
            existing: [1, 5, 10, 12],
            input: [7],
            expectedNew: [7],
            expectedRanges: [1, 5, 7, 7, 10, 12]);

    [Fact]
    public void ARangeGrowsAtItsBeginningToo() =>
        AssertTaken(existing: [10, 12], input: [9], expectedNew: [9], expectedRanges: [9, 12]);

    /// <summary>After a chip reset the rest of a number block is skipped (HLD 6.8).</summary>
    [Fact]
    public void AJumpInTheNumbersLeavesAHole() =>
        AssertTaken(
            existing: [1, 5],
            input: [6, 17, 18],
            expectedNew: [6, 17, 18],
            expectedRanges: [1, 6, 17, 18]);

    /// <summary>An item kept long without a network arrives after much later ones.</summary>
    [Fact]
    public void AnOldNumberIsStillNew() =>
        AssertTaken(existing: [100, 200], input: [3], expectedNew: [3], expectedRanges: [3, 3, 100, 200]);

    [Fact]
    public void TheNewNumbersKeepTheBatchsOrderAndTheRangesRise() =>
        AssertTaken(
            existing: [4, 5],
            input: [9, 2, 7, 1, 8],
            expectedNew: [9, 2, 7, 1, 8],
            expectedRanges: [1, 2, 4, 5, 7, 9]);

    [Fact]
    public void ANumberTwiceInABatchIsTakenOnce() =>
        AssertTaken(existing: [1, 5], input: [7, 6, 7], expectedNew: [7, 6], expectedRanges: [1, 7]);

    /// <summary>The storage compares the row as it was read, so that array must stay as it is.</summary>
    [Fact]
    public void TheExistingArrayIsNotChanged()
    {
        long[] existing = [1, 5, 8, 8];

        ProcessedSeqs.BuildRanges(existing, [6, 7]);

        Assert.Equal([1, 5, 8, 8], existing);
    }

    [Theory]
    [InlineData(1L, 5L, 8L)]
    [InlineData(5L, 1L)]
    [InlineData(8L, 8L, 1L, 5L)]
    public void ADamagedArrayIsRefused(params long[] damaged)
    {
        Assert.Throws<ArgumentException>(() => ProcessedSeqs.FindNew(damaged, [20]));
        Assert.Throws<ArgumentException>(() => ProcessedSeqs.BuildRanges(damaged, [20]));
    }

    /// <summary>
    /// Random batches, repeats among them, against a plain set of numbers: the same numbers are new, the ranges hold
    /// exactly the set, and between two ranges there is always a hole.
    /// </summary>
    [Fact]
    public void ManyBatchesAgreeWithAPlainSet()
    {
        var random = new Random(Seed: 90);
        var expected = new HashSet<long>();
        long[] ranges = [];

        for (var i = 0; i < 200; i++)
        {
            var batch = RandomBatch(random);
            var expectedNew = batch.Where(expected.Add).ToArray();

            Assert.Equal(expectedNew, ProcessedSeqs.FindNew(ranges, batch));

            ranges = ProcessedSeqs.BuildRanges(ranges, batch);
            Assert.Equal(expected.Order(), ranges.Chunk(2).SelectMany(NumbersOf));
            AssertHolesBetween(ranges);
        }
    }

    private static void AssertTaken(long[] existing, long[] input, long[] expectedNew, long[] expectedRanges)
    {
        Assert.Equal(expectedNew, ProcessedSeqs.FindNew(existing, input));
        Assert.Equal(expectedRanges, ProcessedSeqs.BuildRanges(existing, input));
    }

    private static long[] RandomBatch(Random random) =>
        Enumerable
            .Range(0, random.Next(1, 12))
            .Select(_ => random.NextInt64(1, 1000))
            .ToArray();

    private static IEnumerable<long> NumbersOf(long[] range)
    {
        for (var seq = range[0]; seq <= range[1]; seq++)
            yield return seq;
    }

    private static void AssertHolesBetween(long[] ranges)
    {
        var pairs = ranges.Chunk(2).ToList();

        Assert.All(
            pairs.Zip(pairs.Skip(1)),
            neighbours => Assert.True(neighbours.Second[0] > neighbours.First[1] + 1));
    }
}
