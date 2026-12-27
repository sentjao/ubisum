namespace Ubisum.Kernel;

/// <summary>A new row of the table declared for <typeparamref name="TRow"/> (Kernel spec 4.9).</summary>
public sealed record RowInsert<TRow> : RowChange
    where TRow : notnull
{
    internal RowInsert(TRow row)
    {
        ArgumentNullException.ThrowIfNull(row);
        Row = row;
    }

    public TRow Row { get; }

    public override void WriteTo(IRowChangeWriter writer)
    {
        ArgumentNullException.ThrowIfNull(writer);
        writer.Insert(Row);
    }
}
