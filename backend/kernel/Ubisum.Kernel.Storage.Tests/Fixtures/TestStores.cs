namespace Ubisum.Kernel.Storage.Tests;

/// <summary>Two capabilities' markers, as each capability declares its own (Kernel spec 5.6, item 1).</summary>
public interface IFirstStore : ICapabilityStore;

public interface ISecondStore : ICapabilityStore;

/// <summary>A document the tests store.</summary>
public sealed record Note(Guid Id, string Text);
