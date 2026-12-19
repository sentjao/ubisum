namespace Ubisum.Kernel.Storage;

/// <summary>
/// Step 0's answer to "already processed?" (Kernel spec 4.3, 4.5; the author, 19.12): what an input's processed row
/// says about it. An enum, not a closed set of records: no case carries data, since the caller holds the row it
/// checked. The owner switches over it with a <c>default</c> that throws
/// <see cref="System.Diagnostics.UnreachableException"/>.
/// </summary>
public enum ProcessedCheck
{
    /// <summary>No row: the decision goes on.</summary>
    NotProcessed = 1,

    /// <summary>The same input type and request hash: an exact repeat, "already done"; the decider is not called.</summary>
    AlreadyDone = 2,

    /// <summary>
    /// The same <c>Id</c> with another input type or body: one key used for another request (an app's bug, HLD 11.4),
    /// an error, never "already done".
    /// </summary>
    KeyReused = 3,
}
