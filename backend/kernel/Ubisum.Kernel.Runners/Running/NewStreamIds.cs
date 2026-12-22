namespace Ubisum.Kernel.Runners;

/// <summary>
/// The IDs one decision's <see cref="DecisionContext.NewStreamId"/> gave out, a UUIDv7 each (HLD 5.1): kept, so that an
/// append to one of them is known to start a stream (Kernel spec 4.3 step 1). One per attempt.
/// </summary>
internal sealed class NewStreamIds(TimeProvider time)
{
    private readonly List<Guid> _given = [];

    public IReadOnlyCollection<Guid> Given => _given;

    public Guid Next()
    {
        var id = Guid.CreateVersion7(time.GetUtcNow());
        _given.Add(id);
        return id;
    }
}
