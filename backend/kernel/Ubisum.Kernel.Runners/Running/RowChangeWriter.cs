using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// Queues a decision's row changes into its unit of work (Kernel spec 4.3 step 6), each by the
/// <see cref="ITableWriter{TRow}"/> of its table. One per unit of work.
/// </summary>
internal sealed class RowChangeWriter<TStore>(TableWriters<TStore> writers, UnitOfWork unitOfWork) : IRowChangeWriter
    where TStore : class, ICapabilityStore
{
    public void Insert<TRow>(TRow row)
        where TRow : notnull =>
        writers.Of<TRow>().Insert(unitOfWork, row);

    public void Update<TRow>(TRow read, TRow changed)
        where TRow : notnull =>
        writers.Of<TRow>().Update(unitOfWork, read, changed);
}
