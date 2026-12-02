using Wolverine.Configuration;
using Wolverine.Runtime;

namespace Ubisum.Spike.Wolverine;

/// <summary>
/// The infrastructure listeners that run whatever the gate says (Kernel spec 4.7 item 9, 4.11; BE-12; spike 59, step 1):
/// Wolverine's own - the nodes' control queue in the database, its reply stub, its response and retries queues on Azure
/// Service Bus - and the start probe's. Every other listener a host runs must be a business queue held by a gate; the
/// start checks it and fails on any other (<see cref="Unaccounted"/>), so a listener Wolverine adds by a convention or a
/// new version - shown 02.12: one buffered local queue per handled message type, by its local routing convention,
/// accepting while the gates were closed - is a failed start, not a silent bypass of the gate.
/// </summary>
/// <param name="prefixes">The allowed listeners' addresses, each matched as a prefix (an exact address is its own prefix).</param>
public sealed class ListenerAllowlist(IReadOnlyList<string> prefixes)
{
    /// <summary>Wolverine's own listeners in every host: the database control queue and the reply stub.</summary>
    public static readonly IReadOnlyList<string> Wolverine = ["dbcontrol://", "stub://replies"];

    /// <summary>
    /// Wolverine's own queues on Azure Service Bus for a service: <c>wolverine.response.&lt;service&gt;.&lt;node&gt;</c>
    /// (request/reply; per node, deleted by the broker after 5 min idle) and <c>wolverine.retries.&lt;service&gt;</c> (one
    /// per service: where a subscription's requeued message goes instead of back to its topic).
    /// </summary>
    public static IReadOnlyList<string> AzureServiceBus(string service) =>
        [$"asb://queue/wolverine.response.{service}.", $"asb://queue/wolverine.retries.{service}"];

    public IReadOnlyList<string> Prefixes => prefixes;

    /// <summary>
    /// The listeners neither held by a gate nor on the allowlist - a pure decision (1.7), by address: each listener's
    /// address compared case-insensitively, as Azure Service Bus names are.
    /// </summary>
    public IReadOnlyList<Uri> Unaccounted(IEnumerable<Uri> listeners, IReadOnlySet<Uri> gated) =>
    [
        .. listeners.Where(listener => !gated.Contains(listener) && !IsAllowed(listener)),
    ];

    private bool IsAllowed(Uri listener) =>
        prefixes.Any(prefix => listener.ToString().StartsWith(prefix, StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// The gates' business listeners that are not durable - a pure decision (1.7). Every business listener must be durable
    /// (the author, 02.12): it stores a received message in the capability's inbox before handling it, so a deferral - the
    /// gate's bounce or Wolverine's <c>Requeue()</c> - goes back to that inbox, never to the broker (a non-durable
    /// subscription listener sends a copy to Wolverine's retries queue, or with system queues off back to its topic, to
    /// every subscription).
    /// </summary>
    public static IReadOnlyList<Uri> NotDurable(IEnumerable<(Uri Listener, EndpointMode Mode)> gated) =>
        [.. gated.Where(listener => listener.Mode != EndpointMode.Durable).Select(listener => listener.Listener)];

    /// <summary>Every listener Wolverine built for this host.</summary>
    public static IEnumerable<Uri> ListenersOf(IWolverineRuntime runtime) =>
        runtime.Options.Transports.AllEndpoints().Where(endpoint => endpoint.IsListener).Select(endpoint => endpoint.Uri);
}

/// <summary>A business listener held by a gate but not durable: the start fails.</summary>
public sealed class NonDurableBusinessListenerException(IReadOnlyList<Uri> listeners)
    : Exception($"business listeners not durable: {string.Join(", ", listeners)} - every business listener stores in its capability's inbox first; a configuration bug");

/// <summary>A listener neither held by a gate nor on the allowlist: the start fails.</summary>
public sealed class UnaccountedListenerException(IReadOnlyList<Uri> listeners)
    : Exception($"listeners neither held by a gate nor on the infrastructure allowlist: {string.Join(", ", listeners)} - a configuration bug");
