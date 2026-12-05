using System.Text.Json.Nodes;

namespace Ubisum.Kernel.Wire;

/// <summary>
/// One <c>Up</c> step of a message contract (Kernel spec 6.6): it raises the JSON of the form <see cref="From"/> to
/// <c>From + 1</c>, in place. Written by the contract's owner, one instance class per step, in its Upcasting project;
/// the Kernel chains the steps before deserializing an older message. No <c>Down</c>. This interface never changes (1.4).
/// </summary>
/// <typeparam name="TContract">The contract the step belongs to; it only ties the step to its type.</typeparam>
public interface IUpStep<TContract>
{
    /// <summary>The form this step raises, to <c>From + 1</c>.</summary>
    int From { get; }

    /// <summary>Raises the message's JSON by one form, in place.</summary>
    void Up(JsonObject json);
}
