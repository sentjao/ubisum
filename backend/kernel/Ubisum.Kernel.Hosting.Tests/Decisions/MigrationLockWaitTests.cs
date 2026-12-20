using Npgsql;

namespace Ubisum.Kernel.Hosting.Tests;

/// <summary>The wait for the migration lock (row 1.12b, point 5a; the author, 20.12): only the lock's timeout is retried.</summary>
public sealed class MigrationLockWaitTests
{
    [Fact]
    public void The_lock_timeout_is_retried_after_one_second()
    {
        Assert.Equal(MigrationLockWaitAction.Retry, MigrationLockWait.Decide(PostgresError("55P03")));
        Assert.Equal(TimeSpan.FromSeconds(1), MigrationLockWait.RetryAfter);
    }

    [Theory]
    [InlineData("57014")]   // query_canceled: the statement_timeout
    [InlineData("42501")]   // insufficient_privilege
    [InlineData("57P01")]   // admin_shutdown
    public void Another_server_error_fails_the_start(string sqlState) =>
        Assert.Equal(MigrationLockWaitAction.Fail, MigrationLockWait.Decide(PostgresError(sqlState)));

    [Fact]
    public void A_lost_connection_fails_the_start() =>
        Assert.Equal(MigrationLockWaitAction.Fail, MigrationLockWait.Decide(new NpgsqlException("the connection is lost")));

    private static PostgresException PostgresError(string sqlState) =>
        new("the test's error", "ERROR", "ERROR", sqlState);
}
