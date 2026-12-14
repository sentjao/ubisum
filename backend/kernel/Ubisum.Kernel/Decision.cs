namespace Ubisum.Kernel;

/// <summary>
/// What a decider decided on one input (Kernel spec 4.1, 4.9). A closed hierarchy: <see cref="Accepted"/>,
/// <see cref="Rejected"/> (commands only) or <see cref="Quarantined"/> (facts only); the runner checks the kind with
/// <see cref="Accepts"/>. A code — a refusal's or an "already so" — is a member of the capability's code enum, each member
/// with <c>[JsonStringEnumMemberName]</c>, whose literal is what the wire carries (4.1).
/// </summary>
/// <typeparam name="TEvent">The events of the decider's streams.</typeparam>
public abstract record Decision<TEvent>
{
    private Decision()
    {
    }

    /// <summary>
    /// Whether the decision is allowed for an input of this kind (4.2). A refusal of a fact or a quarantine of a
    /// command is an error, not a decision.
    /// </summary>
    public virtual bool Accepts(InputKind kind) => true;

    /// <summary>
    /// Accepted (4.1, 4.9): the writes, one per stream, and the parts of the input to quarantine. With no writes it may
    /// carry an "already so" code — a goal already reached is accepted, never refused.
    /// </summary>
    public sealed record Accepted : Decision<TEvent>
    {
        /// <param name="writes">One per stream: an append to a stream the decision read, or a new stream.</param>
        /// <param name="quarantinedParts">The parts never processed further, each with its reason; none by default.</param>
        /// <param name="alreadySo">The capability's code when the goal already holds; only with no writes.</param>
        public Accepted(
            IReadOnlyList<StreamWrite> writes,
            IReadOnlyList<QuarantinedPart>? quarantinedParts = null,
            Enum? alreadySo = null)
        {
            Writes = writes;
            QuarantinedParts = quarantinedParts ?? [];
            AlreadySo = alreadySo;
        }

        public IReadOnlyList<StreamWrite> Writes
        {
            get;
            init => field = AlreadySo is null || value is not { Count: > 0 }
                ? OnePerStream(value)
                : throw new ArgumentException("\"Already so\" means nothing to write (4.1).", nameof(value));
        }

        public IReadOnlyList<QuarantinedPart> QuarantinedParts { get; init => field = NoNulls(value); }

        public Enum? AlreadySo
        {
            get;
            init => field = value is null || Writes.Count == 0
                ? value
                : throw new ArgumentException("\"Already so\" means nothing to write (4.1).", nameof(value));
        }

        private static IReadOnlyList<StreamWrite> OnePerStream(IReadOnlyList<StreamWrite> writes)
        {
            NoNulls(writes);
            if (writes.DistinctBy(w => w.StreamId).Count() != writes.Count)
                throw new ArgumentException("One write per stream (4.9).", nameof(writes));
            return writes;
        }
    }

    /// <summary>A command that cannot be done and has not been (4.1, HLD 7.3). Commits nothing.</summary>
    public sealed record Rejected(Enum Code) : Decision<TEvent>
    {
        public Enum Code { get; init => field = Required(value); } = Required(Code);

        /// <summary>Only a command is refused (4.2).</summary>
        public override bool Accepts(InputKind kind) => kind == InputKind.Command;
    }

    /// <summary>A fact the decider cannot place, quarantined whole (4.9) — a firmware or contract bug.</summary>
    public sealed record Quarantined(string Reason) : Decision<TEvent>
    {
        /// <summary>A diagnostic for the support task, not a code for the app.</summary>
        public string Reason { get; init => field = Text(value); } = Text(Reason);

        /// <summary>Only a fact is quarantined (4.2).</summary>
        public override bool Accepts(InputKind kind) => kind == InputKind.Fact;
    }

    /// <summary>The events a decision writes to one stream (4.9): an <see cref="Append"/> or a <see cref="Start"/>.</summary>
    public abstract record StreamWrite
    {
        private protected StreamWrite(Guid streamId, IReadOnlyList<TEvent> events)
        {
            StreamId = streamId;
            Events = events;
        }

        public Guid StreamId
        {
            get;
            init => field = value != Guid.Empty
                ? value
                : throw new ArgumentException("A stream's ID is never empty.", nameof(value));
        }

        /// <summary>Never none: an accepted no-op writes nothing.</summary>
        public IReadOnlyList<TEvent> Events
        {
            get;
            init => field = NoNulls(value).Count > 0
                ? value
                : throw new ArgumentException("A write has events; an accepted no-op writes nothing.", nameof(value));
        }
    }

    /// <summary>
    /// Events appended to an existing stream, at the version the decision saw — checked at the commit (4.3 step 6).
    /// </summary>
    public sealed record Append : StreamWrite
    {
        public Append(Guid streamId, long expectedVersion, IReadOnlyList<TEvent> events)
            : base(streamId, events) => ExpectedVersion = expectedVersion;

        public long ExpectedVersion
        {
            get;
            init => field = value > 0
                ? value
                : throw new ArgumentOutOfRangeException(nameof(value), value, "An existing stream has a version.");
        }
    }

    /// <summary>A new stream, its ID from <see cref="DecisionContext.NewStreamId"/> (4.9).</summary>
    public sealed record Start : StreamWrite
    {
        public Start(Guid streamId, IReadOnlyList<TEvent> events)
            : base(streamId, events)
        {
        }
    }

    private static TValue Required<TValue>(TValue value) where TValue : class =>
        value ?? throw new ArgumentNullException(nameof(value));

    private static string Text(string value) =>
        !string.IsNullOrWhiteSpace(value) ? value : throw new ArgumentException("A reason is never empty.", nameof(value));

    private static IReadOnlyList<TItem> NoNulls<TItem>(IReadOnlyList<TItem> items)
    {
        ArgumentNullException.ThrowIfNull(items);
        return items.All(item => item is not null)
            ? items
            : throw new ArgumentException("No item is null.", nameof(items));
    }
}

/// <summary>A part of an input quarantined while the rest is handled (4.9), at its path in the received envelope.</summary>
public sealed record QuarantinedPart(string Path, string Reason)
{
    /// <summary>The part's path in the original received envelope's coordinates, such as <c>items[4]</c>.</summary>
    public string Path { get; init => field = Text(value, "path"); } = Text(Path, "path");

    /// <summary>A diagnostic for the support task (e.g. "seq after INCIDENT_CLOSED 12").</summary>
    public string Reason { get; init => field = Text(value, "reason"); } = Text(Reason, "reason");

    private static string Text(string value, string what) =>
        !string.IsNullOrWhiteSpace(value) ? value : throw new ArgumentException($"A part's {what} is never empty.");
}
