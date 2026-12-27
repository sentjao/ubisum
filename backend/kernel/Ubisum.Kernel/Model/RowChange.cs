namespace Ubisum.Kernel;

/// <summary>
/// One table row that an acceptance changes (Kernel spec 4.9; the author, 27.12): a <see cref="RowInsert{TRow}"/> or a
/// <see cref="RowUpdate{TRow}"/>. By this common base the changes of different tables lie in one list. Made only by
/// <see cref="Accepted{TEvent}"/>; written only by the runner, in the decision's one commit.
/// </summary>
public abstract record RowChange
{
    private protected RowChange()
    {
    }

    /// <summary>
    /// Hands the change to the runner's writer together with its row's type, which the common list does not show.
    /// </summary>
    public abstract void WriteTo(IRowChangeWriter writer);
}
