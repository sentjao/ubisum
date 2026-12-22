namespace Ubisum.Kernel.Diagnostics;

/// <summary>How the handling of one input ended — the outcome line's and the span's <c>ubi.outcome</c> (Kernel spec 8.2).</summary>
public enum Outcome
{
    /// <summary>Committed; "already so" included (4.1).</summary>
    Accepted = 1,

    /// <summary>A command refused — a domain answer, not an error (8.3).</summary>
    Refused = 2,

    /// <summary>A fact quarantined whole (4.9).</summary>
    Quarantined = 3,

    /// <summary>Already processed: a repeat dropped, or "already done" (4.3 step 0).</summary>
    Duplicate = 4,

    /// <summary>The handling threw; retried or dead-lettered (chapter 9).</summary>
    Failed = 5,

    /// <summary>The <c>Id</c> was already used for another request (4.5): the app's bug, answered and not handled.</summary>
    KeyReused = 6,
}
