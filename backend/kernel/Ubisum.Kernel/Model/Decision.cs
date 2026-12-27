namespace Ubisum.Kernel;

/// <summary>
/// What a decider decided on one input (Kernel spec 4.1, 4.9): <see cref="Accepted{TEvent}"/>,
/// <see cref="Rejected{TEvent}"/> (commands only) or <see cref="Quarantined{TEvent}"/> (facts only). Made only by the
/// factories below — <c>Decision&lt;IncidentEvent&gt;.Accept().Append(…).Append(…)</c> — so the hierarchy is closed
/// outside the Kernel. A code — a refusal's or an "already so" — is a <see cref="DecisionCode"/> made from a member of
/// the capability's code enum (4.1).
/// </summary>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
public abstract record Decision<TEvent>
{
    private protected Decision()
    {
    }

    /// <summary>An acceptance that writes nothing yet; add the writes with <c>Append</c>, <c>Insert</c>, <c>Update</c>.</summary>
    public static Accepted<TEvent> Accept() => new([], [], [], null);

    /// <summary>A goal already reached: accepted with nothing to write and the capability's code (4.1).</summary>
    public static Accepted<TEvent> AlreadySo<TCode>(TCode code) where TCode : struct, Enum =>
        new([], [], [], DecisionCode.Of(code));

    /// <summary>A command that cannot be done and has not been (4.1, HLD 7.3).</summary>
    public static Rejected<TEvent> Reject<TCode>(TCode code) where TCode : struct, Enum => new(DecisionCode.Of(code));

    /// <summary>A fact the decider cannot place, quarantined whole (4.9) — a firmware or contract bug.</summary>
    public static Quarantined<TEvent> Quarantine(string reason) => new(reason);

    /// <summary>
    /// Whether the decision is allowed for an input of this kind (4.2). A refusal of a fact or a quarantine of a
    /// command is an error, not a decision.
    /// </summary>
    public virtual bool IsAllowedFor(InputKind kind) => true;
}
