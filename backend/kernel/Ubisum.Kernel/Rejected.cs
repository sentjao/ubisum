namespace Ubisum.Kernel;

/// <summary>A command that cannot be done and has not been (Kernel spec 4.1, HLD 7.3). Commits nothing.</summary>
public sealed record Rejected<TEvent> : Decision<TEvent>
{
    internal Rejected(Enum code) => Code = Require.NotNull(code);

    /// <summary>A member of the capability's code enum (4.1).</summary>
    public Enum Code { get; }

    /// <summary>Only a command is refused (4.2).</summary>
    public override bool IsAllowedFor(InputKind kind) => kind == InputKind.Command;
}
