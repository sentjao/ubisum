using Npgsql;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>Which refusal of a commit is a row's taken key (Kernel spec 4.3 step 7).</summary>
public sealed class TableWritersTests
{
    [Theory]
    [InlineData("23505", "ranges", "pkey_ranges", true)]
    [InlineData("23505", "ranges", "ranges_by_last_seq", false)]
    [InlineData("23514", "ranges", "pkey_ranges", false)]
    [InlineData("23505", "undeclared", "pkey_undeclared", false)]
    [InlineData("23505", "kernel_processed_messages", "pkey_kernel_processed_messages_id", false)]
    [InlineData("40001", null, null, false)]
    public void A_taken_key_is_the_primary_key_of_a_declared_table(
        string sqlState,
        string? table,
        string? constraint,
        bool isTakenKey)
    {
        var map = new StorageMap();
        TablesDatabase.DeclareStorage(map);
        var writers = new TableWriters<IFirstStore>(map.Tables, "public");
        var server = new PostgresException(
            "refused", "ERROR", "ERROR", sqlState, tableName: table, constraintName: constraint);

        Assert.Equal(isTakenKey, writers.IsTakenKey(new CommitOutcome.Refused(server, server)));
    }
}
