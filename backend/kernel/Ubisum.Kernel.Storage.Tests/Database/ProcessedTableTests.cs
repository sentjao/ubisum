using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage.Tests;

/// <summary>
/// The processed table's definition (Kernel spec 4.5; the author, 19.12): its key's name is set explicitly, and today
/// it is the name Weasel would build itself — so a later Weasel's naming cannot silently stop the twin's recognition.
/// </summary>
public sealed class ProcessedTableTests
{
    [Fact]
    public void The_key_s_name_is_set_and_equals_Weasel_s_own_default()
    {
        var weasels = new Table("public.kernel_processed_messages");
        weasels.AddColumn("id", "uuid").AsPrimaryKey();

        Assert.Equal(weasels.PrimaryKeyName, ProcessedTable.Definition("public").PrimaryKeyName);
        Assert.Equal("pkey_kernel_processed_messages_id", ProcessedTable.PrimaryKeyName);
    }

    [Fact]
    public void The_table_lies_in_the_store_s_schema()
    {
        var table = ProcessedTable.Definition("public");

        Assert.Equal("public.kernel_processed_messages", table.Identifier.QualifiedName);
        Assert.Equal(["id"], table.PrimaryKeyColumns);
    }

    [Fact]
    public void Only_the_hash_and_the_actor_s_id_may_be_null()
    {
        var nullable = ProcessedTable.Definition("public").Columns
            .Where(column => column.AllowNulls && !column.IsPrimaryKey)
            .Select(column => column.Name);

        Assert.Equal(["body_hash", "actor_id"], nullable);
    }
}
