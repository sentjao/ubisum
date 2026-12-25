using Ubisum.Kernel.Storage;
using Ubisum.Kernel.Testing;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>The version each stream is committed at (Kernel spec 4.3 steps 1, 6).</summary>
public sealed class StreamCommitsTests
{
    private static readonly Guid _own = new("01935b6e-1c2d-7a00-8000-000000000012");

    private static readonly Guid _other = new("01935b6e-1c2d-7a00-8000-000000000013");

    private static readonly CounterMoved _moved = new(1);

    [Theory]
    [InlineData(7)]
    [InlineData(0)]
    public void The_stream_loaded_is_written_at_its_loaded_version(long version)
    {
        var commit = Assert.Single(StreamCommits.Of(Accept().Append(_own, _moved), Loaded(version), []));

        Assert.Equal((_own, version), (commit.StreamId, commit.LoadedVersion));
        Assert.Equal([_moved], commit.Events);
    }

    [Fact]
    public void An_ID_given_out_starts_a_stream_and_the_loaded_one_is_confirmed()
    {
        var commits = StreamCommits.Of(Accept().Append(_other, _moved), Loaded(7), [_other]);

        Assert.Equal([(_other, 0L, 1), (_own, 7L, 0)], commits.Select(c => (c.StreamId, c.LoadedVersion, c.Events.Count)));
    }

    [Fact]
    public void An_acceptance_without_writes_confirms_the_stream_loaded()
    {
        var commit = Assert.Single(StreamCommits.Of(Accept(), Loaded(7), []));

        Assert.Equal((_own, 7L, 0), (commit.StreamId, commit.LoadedVersion, commit.Events.Count));
    }

    [Fact]
    public void A_stream_neither_loaded_nor_given_out_is_the_decider_s_bug()
    {
        var bug = Assert.Throws<InvalidOperationException>(
            () => StreamCommits.Of(Accept().Append(_other, _moved), Loaded(7), []));

        Assert.Contains(_other.ToString(), bug.Message, StringComparison.Ordinal);
    }

    private static Accepted<CounterMoved> Accept() => Decision<CounterMoved>.Accept();

    private static LoadedStream Loaded(long version) => new(_own, version, []);
}
