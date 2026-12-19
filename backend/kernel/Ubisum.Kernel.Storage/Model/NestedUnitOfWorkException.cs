namespace Ubisum.Kernel.Storage;

/// <summary>
/// A unit of work began while the same async flow was already inside one (Kernel spec 5.2 items 1–2): a bug, never
/// joined. Both are named, so the message alone tells where the nesting came from.
/// </summary>
public sealed class NestedUnitOfWorkException : InvalidOperationException
{
    public NestedUnitOfWorkException(string outer, string inner)
        : base($"A unit of work for {inner} began inside the unit of work for {outer}: one input or one job's step "
               + "is one unit of work, never nested (Kernel spec 5.2)")
    {
        Outer = outer;
        Inner = inner;
    }

    /// <summary>The unit of work the flow was already inside.</summary>
    public string Outer { get; }

    /// <summary>The unit of work that tried to begin inside it.</summary>
    public string Inner { get; }
}
