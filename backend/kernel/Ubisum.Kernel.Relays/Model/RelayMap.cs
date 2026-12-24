using Microsoft.AspNetCore.Http;
using Orleans;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// Which message goes to which grain (Kernel spec 1.10; the author, 23.12). A builder, as EF Core's <c>ModelBuilder</c>,
/// never a service: the Kernel makes one per capability as the host maps its routes, gives it once to
/// <see cref="GrainCapability{TStore}"/>'s <c>MapRelays</c>, reads its links and drops it. A link's rules are
/// <see cref="HttpLinkValidator"/>.
/// </summary>
public sealed class RelayMap
{
    private readonly string _capability;
    private readonly List<HttpLink> _httpLinks = [];

    /// <param name="capability">The name of the capability that fills the map.</param>
    internal RelayMap(string capability) => _capability = capability;

    internal IReadOnlyList<HttpLink> HttpLinks => _httpLinks;

    /// <summary>
    /// A message by internal HTTP to a grain that answers a <see cref="HandlingResult"/>: every ordinary grain. 200 with
    /// the case in the body; 422 for <see cref="HandlingResult.KeyReused"/> (9.2).
    /// </summary>
    /// <typeparam name="TBody">The contract type of the body.</typeparam>
    /// <typeparam name="TGrain">The grain's interface.</typeparam>
    /// <param name="path">Without <c>/internal</c>, which the Kernel adds: <c>/incidents/decide</c>.</param>
    /// <param name="current">The version of the body's form this code knows: <c>Current</c> of its contract's versions class (6.6).</param>
    /// <param name="key">The grain's key; empty is a bad input, 400, since every field of a contract may be absent (6.6).</param>
    /// <param name="call">The grain's method for this message.</param>
    public void Http<TBody, TGrain>(
        string path,
        int current,
        Func<Message<TBody>, Guid?> key,
        Func<TGrain, Message<TBody>, Task<HandlingResult>> call)
        where TGrain : IGrainWithGuidKey =>
        Add(path, current, key, call, HttpAnswers.ToHandlingResult);

    /// <summary>
    /// A message by internal HTTP to a grain that answers with a class of the capability's Contracts: 200 with it in the
    /// body. For a caller that needs data back in the same call: the device batch (4.10).
    /// </summary>
    /// <typeparam name="TBody">The contract type of the body.</typeparam>
    /// <typeparam name="TGrain">The grain's interface.</typeparam>
    /// <typeparam name="TAnswer">The answer's class, of the capability's Contracts.</typeparam>
    /// <param name="path">Without <c>/internal</c>, which the Kernel adds: <c>/device/batch</c>.</param>
    /// <param name="current">The version of the body's form this code knows: <c>Current</c> of its contract's versions class (6.6).</param>
    /// <param name="key">The grain's key; empty is a bad input, 400, since every field of a contract may be absent (6.6).</param>
    /// <param name="call">The grain's method for this message.</param>
    /// <exception cref="InvalidOperationException">
    /// <typeparamref name="TAnswer"/> is a <see cref="HandlingResult"/>: a reused key would go out as 200.
    /// </exception>
    public void Http<TBody, TGrain, TAnswer>(
        string path,
        int current,
        Func<Message<TBody>, Guid?> key,
        Func<TGrain, Message<TBody>, Task<TAnswer>> call)
        where TGrain : IGrainWithGuidKey
        where TAnswer : class
    {
        if (typeof(TAnswer).IsAssignableTo(typeof(HandlingResult)))
        {
            throw new InvalidOperationException(
                $"The link {path} of {_capability} names {typeof(TAnswer).Name} as an answer of its own; " +
                "a grain that answers a HandlingResult is declared by Http<TBody, TGrain> (Kernel spec 1.10)");
        }

        Add(path, current, key, call, HttpAnswers.ToOwnAnswer);
    }

    private void Add<TBody, TGrain, TAnswer>(
        string path,
        int current,
        Func<Message<TBody>, Guid?> key,
        Func<TGrain, Message<TBody>, Task<TAnswer>> call,
        Func<TAnswer, IResult> toHttp)
        where TGrain : IGrainWithGuidKey
    {
        ArgumentNullException.ThrowIfNull(path);
        ArgumentNullException.ThrowIfNull(key);
        ArgumentNullException.ThrowIfNull(call);
        var capability = _capability;
        _httpLinks.Add(new HttpLink(capability, path, current, typeof(TBody), (admission, grains, log) =>
            new HttpRelay<TBody, TGrain, TAnswer>(capability, key, call, toHttp, admission, grains, log).HandleAsync));
    }
}
