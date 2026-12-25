using System.Text.Json;
using JasperFx;
using JasperFx.Events;
using Marten.Exceptions;
using Npgsql;
using JasperFxStreamCollision = JasperFx.Events.ExistingStreamIdCollisionException;
using MartenStreamCollision = Marten.Exceptions.ExistingStreamIdCollisionException;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The commit's outcome from what Marten threw (Kernel spec 4.3 step 7; the author, 19.12): the known list explicit
/// and narrow, everything else unknown. The exceptions are built as Marten 9.64.1 builds them; the integration tests
/// (<c>UnitOfWorkExecutorTests</c>) meet the real ones.
/// </summary>
public sealed class CommitClassificationTests
{
    private static readonly Guid _streamId = new("7f3a1c2e-4b5d-4e6f-8a9b-0c1d2e3f4a5b");

    public static TheoryData<Exception> Conflicts =>
    [
        new ConcurrencyException("Expected the existing version to be 3, but was 4", typeof(Note), _streamId),
        new EventStreamUnexpectedMaxEventIdException(_streamId, typeof(Note), 3, 4),
        new MartenStreamCollision(_streamId, typeof(Note)),
        new JasperFxStreamCollision(_streamId, typeof(Note)),
        new DocumentAlreadyExistsException(null, typeof(Note), _streamId),
        new AggregateException(
            new EventStreamUnexpectedMaxEventIdException(_streamId, typeof(Note), 3, -1),
            new EventStreamUnexpectedMaxEventIdException(Guid.NewGuid(), typeof(Note), 1, -1)),
    ];

    [Theory]
    [MemberData(nameof(Conflicts))]
    public void Marten_s_conflict_types_are_a_version_conflict(Exception thrown)
    {
        var outcome = Assert.IsType<CommitOutcome.VersionConflict>(CommitClassification.Of(thrown));

        Assert.Same(thrown, outcome.Exception);
    }

    [Theory]
    [InlineData(PostgresErrorCodes.UniqueViolation)]
    [InlineData(PostgresErrorCodes.ForeignKeyViolation)]
    [InlineData(PostgresErrorCodes.CheckViolation)]
    [InlineData(PostgresErrorCodes.NotNullViolation)]
    [InlineData(PostgresErrorCodes.ExclusionViolation)]
    [InlineData(PostgresErrorCodes.SerializationFailure)]
    [InlineData(PostgresErrorCodes.DeadlockDetected)]
    public void The_server_s_refusal_is_refused(string sqlState)
    {
        var server = Server(sqlState);

        var outcome = Assert.IsType<CommitOutcome.Refused>(CommitClassification.Of(server));

        Assert.Same(server, outcome.Server);
    }

    [Fact]
    public void The_refusal_is_found_inside_Marten_s_wrappers()
    {
        var server = Server(PostgresErrorCodes.UniqueViolation, constraint: "pkey_mt_doc_note_id");
        var wrapped = new MartenCommandException(command: null, new DocumentAlreadyExistsException(server, typeof(Note), 1));

        var outcome = Assert.IsType<CommitOutcome.Refused>(CommitClassification.Of(wrapped));

        Assert.Same(wrapped, outcome.Exception);
        Assert.Same(server, outcome.Server);
        Assert.Equal("pkey_mt_doc_note_id", outcome.Server.ConstraintName);
    }

    [Fact]
    public void A_serialization_failure_Marten_renamed_is_still_refused()
    {
        var server = Server(PostgresErrorCodes.SerializationFailure);

        var outcome = Assert.IsType<CommitOutcome.Refused>(CommitClassification.Of(new ConcurrentUpdateException(server)));

        Assert.Same(server, outcome.Server);
    }

    public static TheoryData<Exception> Unknowns =>
    [
        Server("40003"),                                          // statement completion unknown: class 40, not by code
        Server(PostgresErrorCodes.QueryCanceled),                 // 57014, a statement's time-out
        Server(PostgresErrorCodes.ConnectionFailure),             // class 08
        new MartenCommandException(command: null, Server(PostgresErrorCodes.AdminShutdown)),
        new NpgsqlException("Exception while reading from stream", new IOException("connection reset")),
        new OperationCanceledException(),                         // the budget's cancellation
        new TimeoutException(),
        new JsonException("cannot serialize"),                    // before the batch or after the commit: cannot tell
        new AggregateException(
            new EventStreamUnexpectedMaxEventIdException(_streamId, typeof(Note), 3, -1),
            new IOException("connection reset")),
    ];

    [Theory]
    [MemberData(nameof(Unknowns))]
    public void Everything_else_is_unknown(Exception thrown)
    {
        var outcome = Assert.IsType<CommitOutcome.Unknown>(CommitClassification.Of(thrown));

        Assert.Same(thrown, outcome.Exception);
    }

    private static PostgresException Server(string sqlState, string? constraint = null) =>
        new("refused", "ERROR", "ERROR", sqlState, tableName: "mt_doc_note", constraintName: constraint);
}
