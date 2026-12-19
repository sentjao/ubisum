using Marten;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The processed table's definition (Kernel spec 4.5; the author, 19.12): <c>kernel_processed_messages</c>, in the
/// capability's store schema with the Kernel's other tables (5.6 item 4), so it is created and migrated with the
/// store — by the start's migration (plan row 1.12), in the tests by their stand-in. Its key's name is set, not left
/// to Weasel, because a twin is recognised by it (<see cref="ProcessedRow.IsTwin"/>).
/// </summary>
internal static class ProcessedTable
{
    public const string Name = "kernel_processed_messages";

    /// <summary>Weasel 9.51's own default, <c>pkey_</c> + the table + the key's columns — set explicitly.</summary>
    public const string PrimaryKeyName = "pkey_kernel_processed_messages_id";

    /// <summary>Adds the table to the store's own schema objects.</summary>
    public static void DeclareIn(StoreOptions options) =>
        options.Storage.ExtendedSchemaObjects.Add(Definition(options.DatabaseSchemaName));

    /// <summary>The table in <paramref name="schema"/>, as spec 4.5 shows it.</summary>
    public static Table Definition(string schema)
    {
        var table = new Table($"{schema}.{Name}");
        table.AddColumn("id", "uuid").AsPrimaryKey();
        table.AddColumn("stream_id", "text").NotNull();
        table.AddColumn("input_type", "text").NotNull();
        table.AddColumn("body_hash", "bytea");
        table.AddColumn("actor_type", "text").NotNull();
        table.AddColumn("actor_id", "uuid");
        table.AddColumn("received_at", "timestamptz").NotNull();
        table.AddColumn("processed_at", "timestamptz").NotNull();
        table.PrimaryKeyName = PrimaryKeyName;
        return table;
    }
}
