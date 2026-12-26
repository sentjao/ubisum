using Microsoft.Extensions.DependencyInjection;
using Weasel.Postgresql.Tables;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// A table of the storage map (Kernel spec 5.4), whatever its row: what the store and the services take from it.
/// </summary>
internal abstract class TableDeclaration(string name)
{
    public string Name { get; } = name;

    /// <summary>The table for the store's schema objects, so the start's migration makes it.</summary>
    public abstract Table DefinitionIn(string schema);

    /// <summary>Registers the table's writer.</summary>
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
    /// <summary>
    /// The key's name is set, not left to Weasel: short however many columns the key has, and never changed by a later
    /// Weasel's naming.
    /// </summary>
    public override Table DefinitionIn(string schema)
    {
        var table = new Table($"{schema}.{Name}");
        foreach (var column in columns)
        {
            AddTo(table, column);
        }

        table.PrimaryKeyName = $"pkey_{Name}";
        return table;
    }

    public override void AddWriter<TStore>(IServiceCollection services)
    {
        ThrowIfRegistered(services);
        services.AddSingleton<ITableWriter<TRow>>(provider =>
        {
            var store = provider.GetRequiredService<TStore>();
            return new TableWriter<TRow>(DefinitionIn(store.Options.DatabaseSchemaName), columns);
        });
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
