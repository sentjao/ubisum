namespace Ubisum.Kernel;

/// <summary>A command that cannot be done and has not been (Kernel spec 4.1, HLD 7.3). Commits nothing.</summary>
public sealed record Rejected<TEvent> : Decision<TEvent>
{
    internal Rejected(DecisionCode code) => Code = code;

    public DecisionCode Code { get; }

    /// <summary>Only a command is refused (4.2).</summary>
    public override bool IsAllowedFor(InputKind kind) => kind == InputKind.Command;
}
