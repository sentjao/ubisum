namespace Ubisum.Kernel;

/// <summary>A fact the decider cannot place, quarantined whole (Kernel spec 4.9) — a firmware or contract bug.</summary>
public sealed record Quarantined<TEvent> : Decision<TEvent>
{
    internal Quarantined(string reason) => Reason = Require.Text(reason, nameof(reason));

    /// <summary>A diagnostic for the support task, not a code for the app.</summary>
    public string Reason { get; }

    /// <summary>Only a fact is quarantined (4.2).</summary>
    public override bool IsAllowedFor(InputKind kind) => kind == InputKind.Fact;
}
