using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The version each stream is committed at (Kernel spec 4.3 steps 1, 6).</summary>
public sealed class StreamCommitsTests
{
    private static readonly Guid Own = new("01935b6e-1c2d-7a00-8000-000000000012");

    private static readonly Guid Other = new("01935b6e-1c2d-7a00-8000-000000000013");

    private static readonly CounterMoved Moved = new(1);

    [Theory]
    [InlineData(7)]
    [InlineData(0)]
    public void The_stream_loaded_is_written_at_its_loaded_version(long version)
    {
        var commit = Assert.Single(StreamCommits.Of(Accept().Append(Own, Moved), Loaded(version), []));

        Assert.Equal((Own, version), (commit.StreamId, commit.LoadedVersion));
        Assert.Equal([Moved], commit.Events);
    }

    [Fact]
    public void An_ID_given_out_starts_a_stream_and_the_loaded_one_is_confirmed()
    {
        var commits = StreamCommits.Of(Accept().Append(Other, Moved), Loaded(7), [Other]);

        Assert.Equal([(Other, 0L, 1), (Own, 7L, 0)], commits.Select(c => (c.StreamId, c.LoadedVersion, c.Events.Count)));
    }

    [Fact]
    public void An_acceptance_without_writes_confirms_the_stream_loaded()
    {
        var commit = Assert.Single(StreamCommits.Of(Accept(), Loaded(7), []));

        Assert.Equal((Own, 7L, 0), (commit.StreamId, commit.LoadedVersion, commit.Events.Count));
    }

    [Fact]
    public void A_stream_neither_loaded_nor_given_out_is_the_decider_s_bug()
    {
        var bug = Assert.Throws<InvalidOperationException>(
            () => StreamCommits.Of(Accept().Append(Other, Moved), Loaded(7), []));

        Assert.Contains(Other.ToString(), bug.Message, StringComparison.Ordinal);
    }

    private static Accepted<CounterMoved> Accept() => Decision<CounterMoved>.Accept();

    private static LoadedStream Loaded(long version) => new(Own, version, []);
}
