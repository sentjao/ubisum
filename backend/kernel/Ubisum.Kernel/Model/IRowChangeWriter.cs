namespace Ubisum.Kernel;

/// <summary>
/// Takes a decision's row changes, each with its row's type (Kernel spec 4.9). Implemented by the runner alone, over
/// the tables' own writers, which are in <c>Ubisum.Kernel.Storage</c> and not known here.
/// </summary>
public interface IRowChangeWriter
{
    /// <summary>A new row.</summary>
    void Insert<TRow>(TRow row)
        where TRow : notnull;

    /// <summary>A change of the row as it was read.</summary>
    void Update<TRow>(TRow read, TRow changed)
        where TRow : notnull;
}
