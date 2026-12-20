namespace Ubisum.Kernel.Hosting;

/// <summary>Where one difference between the capability's model and its database goes (Kernel spec 11.1, 11.2).</summary>
internal enum SchemaChangeKind
{
    /// <summary>Expanding, unknown to the old revision: applied at the start, in the delta's one transaction.</summary>
    AtStart,

    /// <summary>Restricting what the old revision still writes: left for post-lease step 0 (plan row 1.12c), <c>Information</c> at start.</summary>
    AtStepZero,

    /// <summary>A change of an existing item — a drop and an add; ours go under a new name: skipped, <c>Warning</c>.</summary>
    SkippedChange,

    /// <summary>An extra in the database, a declared removal, storage or partitions: skipped, <c>Information</c>.</summary>
    SkippedOther,

    /// <summary>A missing column that cannot be added (NOT NULL, no default): the start is refused, naming it.</summary>
    RefusesTheStart,
}

/// <summary>
/// One difference sorted (Kernel spec 11.1; row 1.12b, point 4): what it is, where it goes, and for
/// <see cref="SchemaChangeKind.AtStart"/> and <see cref="SchemaChangeKind.AtStepZero"/> its SQL, from Weasel's writers
/// (row 1.12c).
/// </summary>
/// <param name="Kind">Where it goes.</param>
/// <param name="Object">The object it belongs to, qualified: <c>public.mt_doc_widget</c>.</param>
/// <param name="What">What it is, for its line: <c>the new column "name"</c>.</param>
/// <param name="Sql">The SQL that applies it, for <see cref="SchemaChangeKind.AtStart"/> and <see cref="SchemaChangeKind.AtStepZero"/> only.</param>
internal sealed record SchemaChange(SchemaChangeKind Kind, string Object, string What, string? Sql = null)
{
    public override string ToString() => $"{Object}: {What}";
}
