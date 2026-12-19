using Npgsql;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// One row of a capability's processed table, <c>kernel_processed_messages</c> (Kernel spec 4.5): the mark that an
/// input with this <c>Id</c> was decided and committed. Only the runner writes it, in the decision's commit
/// (<see cref="ProcessedMessages{TStore}.Record{T}"/>); it is read in the state's snapshot (4.3 step 1).
/// </summary>
/// <param name="Id">The input's <c>Id</c>, the table's whole key.</param>
/// <param name="StreamId">Which instance decided it, kept for investigation.</param>
/// <param name="InputType">
/// The input's contract type by its full name (6.1); for people it also tells the <c>Id</c>'s kind (2.4).
/// </param>
/// <param name="BodyHash">Owner actions only: SHA-256 of the app's request body, from <c>ubi-request-hash</c>.</param>
/// <param name="ActorType">
/// The actor's kind as <c>ubi-actor</c> writes it: <c>person</c>, <c>staff</c>, <c>device</c>, <c>login</c>,
/// <c>system</c>.
/// </param>
/// <param name="ActorId">The actor's GUID; null for <c>system</c>.</param>
/// <param name="ReceivedAt">The input's <c>ReceivedAt</c>.</param>
/// <param name="ProcessedAt">Our clock's time when the runner queued the row (3.1), never the database's.</param>
public sealed record ProcessedRow(
    MessageId Id,
    string StreamId,
    string InputType,
    byte[]? BodyHash,
    string ActorType,
    Guid? ActorId,
    DateTimeOffset ReceivedAt,
    DateTimeOffset ProcessedAt)
{
    /// <summary>
    /// Step 0's comparison (4.3): no row → not processed; the same input type and body hash → already done; anything
    /// else → the key reused. Types are compared ordinally and hashes byte by byte; two nulls are equal, since facts
    /// and a process's commands carry no hash. It also answers after a twin's refusal, on the winner's row (step 7).
    /// </summary>
    /// <param name="row">The row read for the input's <c>Id</c>, or null when there is none.</param>
    /// <param name="input">The input being handled.</param>
    /// <exception cref="ArgumentException"><paramref name="row"/> is another input's: the caller's bug.</exception>
    public static ProcessedCheck Check<T>(ProcessedRow? row, Message<T> input)
    {
        ArgumentNullException.ThrowIfNull(input);
        if (row is null)
        {
            return ProcessedCheck.NotProcessed;
        }

        if (row.Id != input.Id)
        {
            throw new ArgumentException($"The row is {row.Id}'s, the input is {input.Id}.", nameof(row));
        }

        return IsSameRequest(row, InputTypeOf<T>(), input.RequestHash)
            ? ProcessedCheck.AlreadyDone
            : ProcessedCheck.KeyReused;
    }

    /// <summary>
    /// A twin committed first (4.3 step 7): the commit was refused by this table's primary key, <c>23505</c> on
    /// <c>pkey_kernel_processed_messages_id</c>. A <c>23505</c> on another key, such as a stream's version, is no
    /// twin. The schema is not compared: a capability's database has one such table.
    /// </summary>
    /// <param name="refused">The commit's outcome.</param>
    public static bool IsTwin(CommitOutcome.Refused refused)
    {
        ArgumentNullException.ThrowIfNull(refused);
        var server = refused.Server;
        return server.SqlState == PostgresErrorCodes.UniqueViolation
               && string.Equals(server.TableName, ProcessedTable.Name, StringComparison.Ordinal)
               && string.Equals(server.ConstraintName, ProcessedTable.PrimaryKeyName, StringComparison.Ordinal);
    }

    /// <summary>The input's contract type by its full name (6.1): a closed type, as every <c>T</c> at run time, has one.</summary>
    internal static string InputTypeOf<T>() => typeof(T).FullName!;

    private static bool IsSameRequest(ProcessedRow row, string inputType, byte[]? bodyHash) =>
        string.Equals(row.InputType, inputType, StringComparison.Ordinal) && IsSameHash(row.BodyHash, bodyHash);

    private static bool IsSameHash(byte[]? stored, byte[]? received) =>
        stored is null || received is null
            ? stored is null && received is null
            : stored.AsSpan().SequenceEqual(received);
}
