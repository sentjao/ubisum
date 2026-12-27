using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// A capability's load class (Kernel spec 4.1, 4.3 step 1; the author, 27.12): it says which table rows a decision needs.
/// The runner calls it in the snapshot the stream is loaded in, so the rows and the events are of one moment, and again
/// on every attempt. A stateless singleton with no other way to the database than the reader it is given.
/// </summary>
/// <typeparam name="TInput">The input's body: <c>DeviceBatch</c>.</typeparam>
/// <typeparam name="TRows">The rows of the decision, <see cref="IRowsDecider{TState,TRows,TEvent}"/>'s own.</typeparam>
public interface IRowsLoad<TInput, TRows>
{
    /// <summary>Reads the rows.</summary>
    /// <param name="reader">The snapshot's reader; not to be kept, the snapshot ends with the load.</param>
    /// <param name="input">The input to be decided.</param>
    /// <param name="cancellationToken">The input's handling budget.</param>
    Task<TRows> LoadAsync(ISnapshotReader reader, Message<TInput> input, CancellationToken cancellationToken);
}
