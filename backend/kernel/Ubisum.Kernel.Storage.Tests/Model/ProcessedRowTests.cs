using System.Security.Cryptography;
using Npgsql;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// Step 0's comparison and the twin's recognition (Kernel spec 4.3 steps 0 and 7, 4.5; the author, 19.12): pure
/// functions over a row and an input, or over the commit's refusal.
/// </summary>
public sealed class ProcessedRowTests
{
    private static readonly Guid _personId = new("5b1d2c3e-8f4a-4b6c-9d0e-1f2a3b4c5d6e");

    private static readonly DateTimeOffset _receivedAt = new(2026, 12, 19, 17, 10, 0, 123, TimeSpan.Zero);

    private static readonly byte[] _stolenBody = SHA256.HashData("""{"decision":"Stolen"}"""u8);

    private static readonly byte[] _itsMeBody = SHA256.HashData("""{"decision":"ItsMe"}"""u8);

    [Fact]
    public void No_row_is_not_processed() =>
        Assert.Equal(ProcessedCheck.NotProcessed, ProcessedRow.Check(null, OwnerAction(_stolenBody)));

    [Fact]
    public void The_same_type_and_body_is_already_done()
    {
        var input = OwnerAction(_stolenBody);

        Assert.Equal(ProcessedCheck.AlreadyDone, ProcessedRow.Check(RowOf(input, _stolenBody), input));
    }

    [Fact]
    public void The_same_type_without_a_hash_on_either_side_is_already_done()
    {
        var input = OwnerAction(bodyHash: null);

        Assert.Equal(ProcessedCheck.AlreadyDone, ProcessedRow.Check(RowOf(input, bodyHash: null), input));
    }

    [Fact]
    public void Another_body_with_the_same_key_is_the_key_reused()
    {
        var input = OwnerAction(_itsMeBody);

        Assert.Equal(ProcessedCheck.KeyReused, ProcessedRow.Check(RowOf(input, _stolenBody), input));
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void A_hash_on_one_side_only_is_the_key_reused(bool storedHasIt)
    {
        var input = OwnerAction(storedHasIt ? null : _stolenBody);

        var check = ProcessedRow.Check(RowOf(input, storedHasIt ? _stolenBody : null), input);

        Assert.Equal(ProcessedCheck.KeyReused, check);
    }

    [Fact]
    public void Another_type_with_the_same_Id_is_the_key_reused()
    {
        var input = OwnerAction(_stolenBody);
        var row = RowOf(input, _stolenBody) with { InputType = typeof(NoteWritten).FullName! };

        Assert.Equal(ProcessedCheck.KeyReused, ProcessedRow.Check(row, input));
    }

    [Fact]
    public void A_row_of_another_input_is_the_caller_s_bug()
    {
        var row = RowOf(OwnerAction(_stolenBody, key: "tap-1"), _stolenBody);

        Assert.Throws<ArgumentException>(() => ProcessedRow.Check(row, OwnerAction(_stolenBody, key: "tap-2")));
    }

    [Fact]
    public void A_unique_violation_on_the_processed_key_is_a_twin() =>
        Assert.True(ProcessedRow.IsTwin(
            Refused(PostgresErrorCodes.UniqueViolation, "kernel_processed_messages", "pkey_kernel_processed_messages_id")));

    [Theory]
    [InlineData(PostgresErrorCodes.UniqueViolation, "mt_streams", "pkey_mt_streams_id")]
    [InlineData(PostgresErrorCodes.UniqueViolation, "kernel_processed_messages", "another_key")]
    [InlineData(PostgresErrorCodes.NotNullViolation, "kernel_processed_messages", "pkey_kernel_processed_messages_id")]
    [InlineData(PostgresErrorCodes.SerializationFailure, null, null)]
    public void Another_key_or_another_refusal_is_no_twin(string sqlState, string? table, string? constraint) =>
        Assert.False(ProcessedRow.IsTwin(Refused(sqlState, table, constraint)));

    private static Message<Note> OwnerAction(byte[]? bodyHash, string key = "tap-1")
    {
        var id = Ids.OwnerAction(_personId, key);
        return new Message<Note>(id, id, id, _receivedAt, new Actor.Person(_personId), new Note(_personId, "a tap"))
        {
            RequestHash = bodyHash,
        };
    }

    private static ProcessedRow RowOf(Message<Note> input, byte[]? bodyHash) =>
        new(
            input.Id,
            "incident-13",
            typeof(Note).FullName!,
            bodyHash?.ToArray(),
            "person",
            _personId,
            input.ReceivedAt,
            input.ReceivedAt.AddMilliseconds(40));

    private static CommitOutcome.Refused Refused(string sqlState, string? table, string? constraint)
    {
        var server = new PostgresException(
            "refused", "ERROR", "ERROR", sqlState, tableName: table, constraintName: constraint);
        return new CommitOutcome.Refused(server, server);
    }
}
