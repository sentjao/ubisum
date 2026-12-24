using System.Text.Json.Serialization;

namespace Ubisum.Kernel;

/// <summary>
/// The runner's answer to its caller (Kernel spec 4.3; the author, 22.12): one closed set for every capability, with no
/// capability's data in it — a <see cref="Decision{TEvent}"/>, with its events, never leaves its capability. A code is
/// its literal, since the caller does not know the capability's code enum. What the runner answered is a value, final for
/// this input; no answer is an exception (9.2). The caller switches over the cases with a <c>default</c> that throws
/// <see cref="System.Diagnostics.UnreachableException"/>.
/// <para>
/// In JSON the case is the field <c>result</c>, first in the object, over internal HTTP and in a grain call alike (2.8
/// path 3; the author, 23.12): <c>{"result":"rejected","code":"no_device"}</c>. An unknown one is a
/// <see cref="System.Text.Json.JsonException"/>, so a new case is first read everywhere and only then sent.
/// </para>
/// </summary>
[JsonPolymorphic(TypeDiscriminatorPropertyName = "result")]
[JsonDerivedType(typeof(Done), "done")]
[JsonDerivedType(typeof(AlreadyDone), "already_done")]
[JsonDerivedType(typeof(AlreadySo), "already_so")]
[JsonDerivedType(typeof(Rejected), "rejected")]
[JsonDerivedType(typeof(Quarantined), "quarantined")]
[JsonDerivedType(typeof(KeyReused), "key_reused")]
public abstract record HandlingResult
{
    private HandlingResult()
    {
    }

    /// <summary>Accepted and committed.</summary>
    public sealed record Done : HandlingResult;

    /// <summary>The same input was committed before (step 0, or a twin met at the commit): nothing was done again.</summary>
    public sealed record AlreadyDone : HandlingResult;

    /// <summary>The goal held already (4.1): accepted, with nothing to write.</summary>
    /// <param name="Code">The capability's code, as its literal.</param>
    public sealed record AlreadySo(string Code) : HandlingResult;

    /// <summary>A command that cannot be done and has not been (4.1).</summary>
    /// <param name="Code">The capability's code, as its literal.</param>
    public sealed record Rejected(string Code) : HandlingResult;

    /// <summary>A fact quarantined whole (4.9).</summary>
    /// <param name="Reason">A diagnostic, not a code for the app.</param>
    public sealed record Quarantined(string Reason) : HandlingResult;

    /// <summary>
    /// The input's <c>Id</c> was already used for another request, with another input type or another body (4.5; HLD
    /// 11.4): the app's bug, never "already done". The client gets 422 (9.2).
    /// </summary>
    /// <param name="StoredType">
    /// The input type of the request committed under this <c>Id</c>; a diagnostic, equal to the one received when only
    /// the body differs.
    /// </param>
    public sealed record KeyReused(string StoredType) : HandlingResult;
}
