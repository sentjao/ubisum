using Marten.Exceptions;
using Npgsql;

namespace Ubisum.Kernel.Runners.Tests;

/// <summary>
/// Which failures are worth sending the same input again (Kernel spec 9.3 item 1; the author, 23.12): Npgsql's own
/// transient ones and the server's three limits, bare and as Marten 9.64.1 wraps them. The integration tests
/// (<see cref="InputRunnerTests"/>) meet the real ones.
/// </summary>
public sealed class TransientFailureExtensionsTests
{
    [Theory]
    [InlineData("57014")]   // query_canceled: statement_timeout
    [InlineData("25P03")]   // idle_in_transaction_session_timeout
    [InlineData("25P04")]   // transaction_timeout
    [InlineData("57P01")]   // admin_shutdown: a failover
    [InlineData("57P03")]   // cannot_connect_now: the server starting
    [InlineData("53300")]   // too_many_connections
    [InlineData("08006")]   // connection_failure
    [InlineData("40001")]   // serialization_failure
    [InlineData("40P01")]   // deadlock_detected
    public void The_server_s_transient_error_is_transient_bare_and_inside_Marten_s_wrappers(string sqlState) =>
        Assert.All(Shapes(Server(sqlState)), failure =>
        {
            Assert.True(failure.IsTransientFailure());
            Assert.Equal(sqlState, failure.ServerSqlState());
        });

    [Theory]
    [InlineData("23505")]   // unique_violation
    [InlineData("28P01")]   // invalid_password
    [InlineData("42P01")]   // undefined_table
    [InlineData("42501")]   // insufficient_privilege
    [InlineData("25P02")]   // in_failed_sql_transaction: a consequence; the first failure is the cause
    [InlineData("22P02")]   // invalid_text_representation
    public void Another_server_error_is_not(string sqlState) =>
        Assert.All(Shapes(Server(sqlState)), failure => Assert.False(failure.IsTransientFailure()));

    public static TheoryData<Exception> NoAnswers =>
    [
        new IOException("connection reset"),
        new System.Net.Sockets.SocketException(10061),   // refused: no server there
        new TimeoutException("Timeout during reading attempt"),
    ];

    [Theory]
    [MemberData(nameof(NoAnswers))]
    public void No_answer_from_the_server_is_transient_and_has_no_SQLSTATE(Exception cause) =>
        Assert.All(Shapes(new NpgsqlException("Exception while reading from stream", cause)), failure =>
        {
            Assert.True(failure.IsTransientFailure());
            Assert.Null(failure.ServerSqlState());
        });

    public static TheoryData<Exception> Others =>
    [
        new InvalidOperationException("a bug in the decision"),
        new TimeoutException("not the database's"),
        new NpgsqlException("a failure of Npgsql's own, with no cause that passes"),
        new OperationCanceledException("the budget's", Server("57014")),   // as Npgsql throws a cancelled command's
    ];

    [Theory]
    [MemberData(nameof(Others))]
    public void Anything_else_and_a_cancellation_is_not(Exception failure) => Assert.False(failure.IsTransientFailure());

    private static PostgresException Server(string sqlState) => new("the test's error", "ERROR", "ERROR", sqlState);

    /// <summary>The failure bare and in each wrapper Marten may put around it on a read.</summary>
    private static Exception[] Shapes(NpgsqlException failure) =>
    [
        failure,
        new MartenCommandException(command: null, failure),
        new ConcurrentUpdateException(failure),
        new MartenCommandException(command: null, new ConcurrentUpdateException(failure)),
    ];
}
