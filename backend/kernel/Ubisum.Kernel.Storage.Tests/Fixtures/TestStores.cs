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

/// <summary>A document the tests store.</summary>
public sealed record Note(Guid Id, string Text);
