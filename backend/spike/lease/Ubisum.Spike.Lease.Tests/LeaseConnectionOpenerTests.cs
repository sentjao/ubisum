using Microsoft.Extensions.Time.Testing;
using Moq;
using Npgsql;

namespace Ubisum.Spike.Lease.Tests;

/// <summary>
/// Opening the lease's connection at start - retried, never fatal (Kernel spec 4.11, the lease, item 6; 5.9): which
/// failures are retried (a pure decision, Npgsql's own <see cref="NpgsqlException.IsTransient"/>), and the retry
/// against a mocked source and a fake clock.
/// </summary>
public sealed class LeaseConnectionOpenerTests
{
    private readonly Mock<ILeaseConnectionSource> _source = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly List<ReplicaEvent> _reports = [];
    private readonly Journal _journal;

    public LeaseConnectionOpenerTests() => _journal = new Journal("B1", _reports.Add, _time);

    [Theory]
    [InlineData("53300", true)] // too many clients - the overlap of a deployment
    [InlineData("57P03", true)] // the server is starting or shutting down
    [InlineData("08006", true)] // a connection failure
    [InlineData("28P01", false)] // a wrong password - a configuration error
    [InlineData("3D000", false)] // the database does not exist
    [InlineData("28000", false)] // the role may not log in
    public void AServerRefusalIsRetriedOnlyWhenTransient(string sqlState, bool retried) =>
        Assert.Equal(retried, LeaseOpening.IsWorthRetrying(Refusal(sqlState)));

    [Fact]
    public void ASocketThatTimedOutIsRetried() =>
        Assert.True(LeaseOpening.IsWorthRetrying(new NpgsqlException("Exception while connecting", new TimeoutException())));

    [Fact]
    public void ABugIsNotRetried() =>
        Assert.False(LeaseOpening.IsWorthRetrying(new InvalidOperationException("a bug")));

    [Fact]
    public async Task TooManyClientsIsRetriedEverySecondAndEachDifferentFailureReportedOnce()
    {
        var connection = new NpgsqlConnection();
        _source.SetupSequence(source => source.OpenAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(Refusal("53300"))
            .ThrowsAsync(Refusal("53300"))
            .ThrowsAsync(Refusal("57P03"))
            .ReturnsAsync(connection);
        var started = _time.GetTimestamp();

        var opened = await OpenAsync();

        Assert.Same(connection, opened);
        Assert.Equal(3 * LeaseOpening.Pause, _time.GetElapsedTime(started));
        Assert.Equal(
            ["attempt 1: the lease's connection could not be opened (53300: refused)", "attempt 3: the lease's connection could not be opened (57P03: refused)"],
            _reports.Where(report => report.Kind == ReplicaEventKind.LeaseConnectionRefused).Select(report => report.Text.Split(" -> ")[0]));
        Assert.Equal("the lease's connection opened at attempt 4", _reports[^1].Text);
    }

    [Fact]
    public async Task AWrongPasswordEndsTheStartAtOnce()
    {
        _source.Setup(source => source.OpenAsync(It.IsAny<CancellationToken>())).ThrowsAsync(Refusal("28P01"));

        var failed = await Assert.ThrowsAsync<PostgresException>(OpenAsync);

        Assert.Equal("28P01", failed.SqlState);
        Assert.Empty(_reports);
        _source.Verify(source => source.OpenAsync(It.IsAny<CancellationToken>()), Times.Once);
    }

    [Fact]
    public async Task AStopDuringThePauseEndsTheAttempts()
    {
        _source.Setup(source => source.OpenAsync(It.IsAny<CancellationToken>())).ThrowsAsync(Refusal("53300"));
        using var stop = new CancellationTokenSource();
        var opening = new LeaseConnectionOpener(_source.Object, _journal, _time).OpenAsync(stop.Token);

        await stop.CancelAsync();

        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => opening);
        _source.Verify(source => source.OpenAsync(It.IsAny<CancellationToken>()), Times.Once);
    }

    private static PostgresException Refusal(string sqlState) => new("refused", "FATAL", "FATAL", sqlState);

    // The mock answers at once, so the opener runs until its next pause; the fake clock is moved on 1 ms at a time.
    private async Task<NpgsqlConnection> OpenAsync()
    {
        var opening = new LeaseConnectionOpener(_source.Object, _journal, _time).OpenAsync(CancellationToken.None);
        while (!opening.IsCompleted)
        {
            _time.Advance(TimeSpan.FromMilliseconds(1));
            await Task.Yield();
        }

        return await opening;
    }
}
