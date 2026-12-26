using Weasel.Postgresql;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The SQL that writes one row of a table, a <c>?</c> for each value, in the order its columns are declared. The names
/// are written as Weasel writes them in the table's own DDL, so a reserved word is quoted in both.
/// </summary>
internal static class RowSql
{
    public static string InsertInto(Table table)
    {
        var names = table.Columns.Select(column => column.QuotedName);
        var values = table.Columns.Select(_ => "?");
        return $"insert into {table.Identifier} ({string.Join(", ", names)}) values ({string.Join(", ", values)})";
    }

    /// <summary>The row as it was read: by all its columns, not by its key alone (Kernel spec 5.1).</summary>
    public static string DeleteFrom(Table table) =>
        $"delete from {table.Identifier} where {string.Join(" and ", table.Columns.Select(Equal))}";

    /// <summary><c>=</c> is never true of two nulls; <c>is not distinct from</c> is, but no index serves it.</summary>
    private static string Equal(TableColumn column) =>
        column.IsPrimaryKey || !column.AllowNulls
            ? $"{column.QuotedName} = ?"
            : $"{column.QuotedName} is not distinct from ?";
}
