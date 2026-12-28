namespace Ubisum.Kernel.Storage.Tests;

/// <summary>Three capabilities' markers, each with its name, as a capability declares its own (Kernel spec 5.6, item 1).</summary>
public interface IFirstStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "first";
}

public interface ISecondStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "second";
}

/// <summary>A capability whose database has no table: what Marten would create, it must not.</summary>
public interface IEmptyStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "empty-one";
}

/// <summary>A capability signed in by an Entra token (Kernel spec 5.7), here a mocked one.</summary>
public interface IEntraStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "entra-one";
}

/// <summary>The unit of work's capability, shared by <c>UnitOfWorkExecutorTests</c> (Kernel spec 5.2).</summary>
public interface IWorkStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "work-one";
}

/// <summary>The processed table's capability, shared by <c>ProcessedMessagesTests</c> (Kernel spec 4.5).</summary>
public interface IProcessedStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "processed-one";
}

/// <summary>The tables' capability, shared by <c>TableWriterTests</c> (Kernel spec 5.1, 5.4).</summary>
public interface ITablesStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "tables-one";
}

/// <summary>A capability that has declared no event, as Device connectivity in slice 1.</summary>
public interface IEventlessStore : ICapabilityStore
{
    static string ICapabilityStore.Capability => "eventless-one";
}

/// <summary>A document the tests store.</summary>
public sealed record Note(Guid Id, string Text);

/// <summary>An event the tests append to a stream.</summary>
public sealed record NoteWritten(string Text);

/// <summary>A row with a composite key and a value, like Device connectivity's processed ranges (HLD 6.8).</summary>
public sealed record RangeRow(Guid DeviceId, long FirstSeq, long LastSeq);

/// <summary>A row with a column of every type a column can be, and two that may be null.</summary>
public sealed record EveryTypeRow(
    Guid Id,
    bool Flag,
    int Count,
    long Seq,
    double Latitude,
    string Text,
    DateTimeOffset At,
    byte[] Bytes,
    long[] Ranges,
    string Json,
    string? Note,
    int? Tries);
