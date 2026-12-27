using Microsoft.Extensions.DependencyInjection;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// Queues a decision's row changes into its unit of work (Kernel spec 4.3 step 6), each by the
/// <see cref="ITableWriter{TRow}"/> of its table, found by the row's type. One per unit of work.
/// </summary>
internal sealed class RowChangeWriter(IServiceProvider services, UnitOfWork unitOfWork) : IRowChangeWriter
{
    public void Insert<TRow>(TRow row)
        where TRow : notnull =>
        WriterOf<TRow>().Insert(unitOfWork, row);

    public void Update<TRow>(TRow read, TRow changed)
        where TRow : notnull =>
        WriterOf<TRow>().Update(unitOfWork, read, changed);

    /// <exception cref="InvalidOperationException">The storage map declares no table of such rows.</exception>
    private ITableWriter<TRow> WriterOf<TRow>() =>
        services.GetService<ITableWriter<TRow>>()
        ?? throw new InvalidOperationException(
            $"The decision changes a row of the type {typeof(TRow).Name}, which has no table: declare it in the "
            + $"capability's storage map, {nameof(StorageMap.Table)}<{typeof(TRow).Name}> (Kernel spec 5.4)");
}
