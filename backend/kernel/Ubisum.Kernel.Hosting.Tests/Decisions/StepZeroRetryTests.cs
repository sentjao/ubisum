using Npgsql;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>
/// Post-lease step 0's retry (row 1.12c, point 3; the author, 20.12): Npgsql's own transient failures are retried, three
/// times, 1 s apart before the jitter; anything else, and a cancellation, ends the step.
/// </summary>
public sealed class StepZeroRetryTests
{
    [Fact]
    public void Three_retries_one_second_apart()
    {
        Assert.Equal(3, StepZeroRetry.MaxRetries);
        Assert.Equal(TimeSpan.FromSeconds(1), StepZeroRetry.Pause);
    }

    [Theory]
    [InlineData("55P03")]   // lock_not_available: the DDL role's lock_timeout
    [InlineData("40001")]   // serialization_failure
    [InlineData("40P01")]   // deadlock_detected
    [InlineData("57P01")]   // admin_shutdown: a failover
    [InlineData("53300")]   // too_many_connections
    [InlineData("08006")]   // connection_failure
    public void A_transient_server_error_is_retried(string sqlState) =>
        Assert.True(StepZeroRetry.ShouldRetry(PostgresError(sqlState)));

    [Fact]
    public void A_transient_error_inside_a_failed_statement_is_retried() =>
        Assert.True(StepZeroRetry.ShouldRetry(FailedStatement(PostgresError("55P03"))));

    [Fact]
    public void A_lost_connection_is_retried() =>
        Assert.True(StepZeroRetry.ShouldRetry(new NpgsqlException("the connection is lost", new IOException("reset"))));

    [Theory]
    [InlineData("23505")]   // unique_violation: duplicates under a new unique index
    [InlineData("23503")]   // foreign_key_violation
    [InlineData("42P07")]   // duplicate_table
    [InlineData("42501")]   // insufficient_privilege
    public void Another_server_error_ends_the_step(string sqlState)
    {
        Assert.False(StepZeroRetry.ShouldRetry(PostgresError(sqlState)));
        Assert.False(StepZeroRetry.ShouldRetry(FailedStatement(PostgresError(sqlState))));
    }

    [Fact]
    public void A_cancellation_and_an_error_of_ours_end_the_step()
    {
        Assert.False(StepZeroRetry.ShouldRetry(new OperationCanceledException("stopped", PostgresError("55P03"))));
        Assert.False(StepZeroRetry.ShouldRetry(new InvalidOperationException("step 0 cannot apply the model")));
    }

    [Fact]
    public void The_retrys_line_names_the_servers_SQLSTATE()
    {
        Assert.Equal("55P03: the test's error", StepZeroRetry.Describe(FailedStatement(PostgresError("55P03"))));
        Assert.Equal("NpgsqlException: lost", StepZeroRetry.Describe(new NpgsqlException("lost")));
    }

    private static PostgresException PostgresError(string sqlState) =>
        new("the test's error", "ERROR", "ERROR", sqlState);

    private static InvalidOperationException FailedStatement(PostgresException failed) =>
        new("incident: step 0 failed at s.widgets: the new unique index \"ux\"; none of it is applied", failed);
}
