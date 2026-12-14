namespace Ubisum.Kernel;

/// <summary>
/// An input's kind, declared when its type is registered — never by a marker interface on the body (Kernel spec 4.2).
/// </summary>
public enum InputKind
{
    /// <summary>May be refused (<see cref="Decision{TEvent}.Rejected"/>), never quarantined.</summary>
    Command = 1,

    /// <summary>Never refused (HLD 7.2); may be quarantined (<see cref="Decision{TEvent}.Quarantined"/>).</summary>
    Fact = 2,
}
