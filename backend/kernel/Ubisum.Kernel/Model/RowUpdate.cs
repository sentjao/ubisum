namespace Ubisum.Kernel;

/// <summary>A changed row of the table declared for <typeparamref name="TRow"/> (Kernel spec 4.9).</summary>
public sealed record RowUpdate<TRow> : RowChange
    where TRow : notnull
{
    internal RowUpdate(TRow read, TRow changed)
    {
        ArgumentNullException.ThrowIfNull(read);
        ArgumentNullException.ThrowIfNull(changed);
        Read = read;
        Changed = changed;
    }

    /// <summary>The row as it was read: changed or deleted since, the commit is a version conflict (5.1).</summary>
    public TRow Read { get; }

    /// <summary>The row to put in its place.</summary>
    public TRow Changed { get; }

    public override void WriteTo(IRowChangeWriter writer)
    {
        ArgumentNullException.ThrowIfNull(writer);
        writer.Update(Read, Changed);
    }
}
