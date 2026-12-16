using Microsoft.Extensions.Logging;
using Microsoft.Extensions.Time.Testing;
using Moq;
using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// The lease's connection opened at start, retried, never fatal (Kernel spec 4.11, the lease, item 6): against a mocked
/// attempt and a fake clock.
/// </summary>
public sealed class LeaseConnectionOpenerTests
{
    private readonly Mock<ILeaseConnectionSource> _source = new(MockBehavior.Strict);
    private readonly FakeTimeProvider _time = new();
    private readonly ListLogger _log = new();

    [Fact]
    public async Task The_first_attempt_that_succeeds_is_not_logged()
    {
        var connection = new NpgsqlConnection();
        _source.Setup(source => source.OpenAsync(It.IsAny<CancellationToken>())).ReturnsAsync(connection);

        Assert.Same(connection, await Opener(jitter: 0).OpenAsync(TestContext.Current.CancellationToken));
        Assert.Empty(_log.Lines);
    }

    [Fact]
    public async Task Each_different_refusal_is_logged_once_and_the_opening_after_them()
    {
        var connection = new NpgsqlConnection();
        _source.SetupSequence(source => source.OpenAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(LeaseOpeningTests.Refusal("53300"))
            .ThrowsAsync(LeaseOpeningTests.Refusal("53300"))
            .ThrowsAsync(LeaseOpeningTests.Refusal("57P03"))
            .ReturnsAsync(connection);

        var opened = await OpenAsync(Opener(jitter: 0));

        Assert.Same(connection, opened);
        Assert.Equal(
            [
                (LogLevel.Warning, 4160, "The lease: attempt 1, its connection could not be opened (53300: refused); " +
                                         "retried every 1 s, never fatal"),
                (LogLevel.Warning, 4160, "The lease: attempt 3, its connection could not be opened (57P03: refused); " +
                                         "retried every 1 s, never fatal"),
                (LogLevel.Information, 4161, "The lease: its connection opened at attempt 4"),
            ],
            _log.Lines.Select(line => (line.Level, line.EventId, line.Text)));
    }

    [Theory]
    [InlineData(0)]
    [InlineData(250)]
    public async Task The_pause_is_one_second_plus_its_jitter(int jitter)
    {
        _source.SetupSequence(source => source.OpenAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(LeaseOpeningTests.Refusal("53300"))
            .ThrowsAsync(LeaseOpeningTests.Refusal("53300"))
            .ReturnsAsync(new NpgsqlConnection());
        var started = _time.GetTimestamp();

        await OpenAsync(Opener(jitter));

        Assert.Equal(2 * (LeaseOpening.Pause + TimeSpan.FromMilliseconds(jitter)), _time.GetElapsedTime(started));
    }

    [Fact]
    public async Task A_wrong_password_ends_the_start_at_once()
    {
        _source.Setup(source => source.OpenAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(LeaseOpeningTests.Refusal("28P01"));

        var failed = await Assert.ThrowsAsync<PostgresException>(
            () => Opener(jitter: 0).OpenAsync(TestContext.Current.CancellationToken));

        Assert.Equal("28P01", failed.SqlState);
        Assert.Empty(_log.Lines);
        _source.Verify(source => source.OpenAsync(It.IsAny<CancellationToken>()), Times.Once);
    }

    [Fact]
    public async Task A_stop_during_the_pause_ends_the_attempts()
    {
        _source.Setup(source => source.OpenAsync(It.IsAny<CancellationToken>()))
            .ThrowsAsync(LeaseOpeningTests.Refusal("53300"));
        using var stop = new CancellationTokenSource();
        var opening = Opener(jitter: 0).OpenAsync(stop.Token);

        await stop.CancelAsync();

        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => opening);
        _source.Verify(source => source.OpenAsync(It.IsAny<CancellationToken>()), Times.Once);
    }

    private LeaseConnectionOpener Opener(int jitter) =>
        new(_source.Object, _log, _time, new FixedJitter(jitter));

    // The mock answers at once, so the opener runs until its next pause; the clock is moved on 1 ms at a time.
    private async Task<NpgsqlConnection> OpenAsync(LeaseConnectionOpener opener)
    {
        var opening = opener.OpenAsync(TestContext.Current.CancellationToken);
        while (!opening.IsCompleted)
        {
            _time.Advance(TimeSpan.FromMilliseconds(1));
            await Task.Yield();
        }

        return await opening;
    }
}
