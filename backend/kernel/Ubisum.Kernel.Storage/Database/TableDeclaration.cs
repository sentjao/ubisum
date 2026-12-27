using Microsoft.Extensions.DependencyInjection;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A table of the storage map (Kernel spec 5.4), whatever its row: what the store and the services take from it.
/// </summary>
internal abstract class TableDeclaration(string name)
{
    public string Name { get; } = name;

    /// <summary>
    /// The key's name is set, not left to Weasel: short however many columns the key has, and never changed by a later
    /// Weasel's naming.
    /// </summary>
    public string PrimaryKeyName { get; } = $"pkey_{name}";

    /// <summary>The type of the table's rows, by which its writer is found.</summary>
    public abstract Type RowType { get; }

    /// <summary>The table for the store's schema objects, so the start's migration makes it.</summary>
    public abstract Table DefinitionIn(string schema);

    /// <summary>The table's writer, an <see cref="ITableWriter{TRow}"/> of <see cref="RowType"/>.</summary>
    public abstract object WriterIn(string schema);

    /// <summary>Registers the table's writer, the one of the capability's <see cref="TableWriters{TStore}"/>.</summary>
    /// <exception cref="InvalidOperationException">
    /// The row type has a table already, in any capability of the host.
    /// </exception>
    public abstract void AddWriter<TStore>(IServiceCollection services)
        where TStore : class, ICapabilityStore;
}

/// <inheritdoc />
internal sealed class TableDeclaration<TRow>(string name, IReadOnlyList<TableColumn<TRow>> columns)
    : TableDeclaration(name)
{
    public override Type RowType =>
        typeof(TRow);

    public override Table DefinitionIn(string schema)
    {
        var table = new Table($"{schema}.{Name}");
        foreach (var column in columns)
        {
            AddTo(table, column);
        }

        table.PrimaryKeyName = PrimaryKeyName;
        return table;
    }

    public override object WriterIn(string schema) =>
        new TableWriter<TRow>(DefinitionIn(schema), columns);

    public override void AddWriter<TStore>(IServiceCollection services)
    {
        ThrowIfRegistered(services);
        services.AddSingleton(provider => provider.GetRequiredService<TableWriters<TStore>>().Of<TRow>());
    }

    private static void AddTo(Table table, TableColumn<TRow> column)
    {
        var added = table.AddColumn(column.Name, column.Type.Name);
        if (column.IsKey)
        {
            added.AsPrimaryKey();
        }
        else if (!column.IsNullable)
        {
            added.NotNull();
        }
    }

    private static void ThrowIfRegistered(IServiceCollection services)
    {
        if (services.Any(descriptor => descriptor.ServiceType == typeof(ITableWriter<TRow>)))
        {
            throw new InvalidOperationException(
                $"The row type {typeof(TRow).Name} has two tables: a writer is found by its row type, so each table " +
                "has a row type of its own (Kernel spec 5.4)");
        }
    }
}
