using Npgsql;

namespace Ubisum.Kernel.Lease.Tests;

/// <summary>
/// Which failure to open the lease's connection is worth another attempt (Kernel spec 4.11, the lease, item 6) —
/// Npgsql's own classification, checked against the Npgsql this package builds with.
/// </summary>
public sealed class LeaseOpeningTests
{
    [Theory]
    [InlineData("53300", true)]   // too many clients: a deployment's overlap
    [InlineData("57P03", true)]   // the server is starting or shutting down
    [InlineData("08006", true)]   // a connection failure
    [InlineData("28P01", false)]  // a wrong password: a configuration error
    [InlineData("28000", false)]  // the role may not log in
    [InlineData("3D000", false)]  // the database does not exist
    public void A_server_refusal_is_retried_only_when_transient(string sqlState, bool retried) =>
        Assert.Equal(retried, LeaseOpening.IsWorthRetrying(Refusal(sqlState)));

    [Fact]
    public void A_socket_that_timed_out_is_retried() =>
        Assert.True(LeaseOpening.IsWorthRetrying(
            new NpgsqlException("Exception while connecting", new TimeoutException())));

    [Fact]
    public void A_bug_is_not_retried() =>
        Assert.False(LeaseOpening.IsWorthRetrying(new InvalidOperationException("a bug")));

    [Fact]
    public void A_server_refusal_is_described_by_its_SQLSTATE_and_text() =>
        Assert.Equal("53300: refused", LeaseOpening.Describe(Refusal("53300")));

    [Fact]
    public void A_client_failure_is_described_by_its_type_and_message() =>
        Assert.Equal(
            "NpgsqlException: Exception while connecting",
            LeaseOpening.Describe(new NpgsqlException("Exception while connecting", new TimeoutException())));

    internal static PostgresException Refusal(string sqlState) => new("refused", "FATAL", "FATAL", sqlState);
}
