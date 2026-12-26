using System.Data.Common;
using JasperFx;
using Marten.Internal.Operations;
using Marten.Storage;
using NpgsqlTypes;
using Weasel.Core;
using Weasel.Postgresql;
using Weasel.Storage;
using IStorageOperation = Marten.Internal.Operations.IStorageOperation;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// One row's write in Marten's batch, which looks at the number of rows changed; Marten's <c>QueueSqlCommand</c> does
/// not (9.64.1). The statement returns a row when it changed one. None: the row is not as it was read, and the whole
/// commit is rolled back, as Marten does for its own versioned documents.
/// </summary>
/// <param name="table">The table's name, for the conflict's message.</param>
/// <param name="sql">The statement of <see cref="RowSql"/>.</param>
/// <param name="values">A value for each of its <c>?</c>.</param>
internal sealed class RowOperation(string table, string sql, IReadOnlyList<ColumnValue> values) : IStorageOperation
{
    /// <summary>
    /// With <see cref="Role"/>, what Marten's own SQL command says: it is not moved among the documents.
    /// </summary>
    public Type DocumentType =>
        typeof(StorageFeatures);

    public OperationRole Role() =>
        OperationRole.Other;

    public void ConfigureCommand(Weasel.Postgresql.ICommandBuilder builder, IStorageSession session)
    {
        var parameters = builder.AppendWithParameters(sql, '?');
        foreach (var (parameter, value) in parameters.Zip(values))
        {
            parameter.NpgsqlDbType = value.Type;
            parameter.Value = value.Value ?? DBNull.Value;
        }
    }

    /// <summary>Marten rolls back when any operation of the batch has added an exception.</summary>
    public async Task PostprocessAsync(DbDataReader reader, IList<Exception> exceptions, CancellationToken token)
    {
        if (!await reader.ReadAsync(token))
        {
            exceptions.Add(new ConcurrencyException($"A row of {table} is not as it was read (Kernel spec 5.1)"));
        }
    }
}

/// <summary>A column's value on its way to the database, null included.</summary>
internal readonly record struct ColumnValue(NpgsqlDbType Type, object? Value);
