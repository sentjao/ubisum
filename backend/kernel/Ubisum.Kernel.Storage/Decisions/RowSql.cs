using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The SQL that writes one row of a table, a <c>?</c> for each value, in the order its columns are declared. Each
/// statement returns a row when it changed one (<see cref="RowOperation"/>). The names are written as Weasel writes them
/// in the table's own DDL, so a reserved word is quoted in both.
/// </summary>
internal static class RowSql
{
    public static string Insert(Table table)
    {
        var names = table.Columns.Select(column => column.QuotedName);
        var values = table.Columns.Select(_ => "?");
        return $"insert into {table.Identifier} ({string.Join(", ", names)}) " +
               $"values ({string.Join(", ", values)}) returning 1";
    }

    /// <summary>The new values first, then the row as it was read.</summary>
    public static string Update(Table table)
    {
        var changes = table.Columns.Select(column => $"{column.QuotedName} = ?");
        return $"update {table.Identifier} set {string.Join(", ", changes)} where {AsRead(table)} returning 1";
    }

    public static string Delete(Table table) =>
        $"delete from {table.Identifier} where {AsRead(table)} returning 1";

    /// <summary>All the columns, not the key alone: a row changed since it was read is not found.</summary>
    private static string AsRead(Table table) =>
        string.Join(" and ", table.Columns.Select(IsAsRead));

    /// <summary><c>=</c> is never true of two nulls; <c>is not distinct from</c> is, but no index serves it.</summary>
    private static string IsAsRead(TableColumn column) =>
        column.IsPrimaryKey || !column.AllowNulls
            ? $"{column.QuotedName} = ?"
            : $"{column.QuotedName} is not distinct from ?";
}
