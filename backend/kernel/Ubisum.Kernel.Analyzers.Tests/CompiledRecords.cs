using Google.Protobuf.WellKnownTypes;

namespace Ubisum.Kernel.Analyzers.Tests;

/// <summary>Records that UBI0006's tests see compiled, as a host sees those of another project.</summary>
public record CompiledRecord(string DeviceId, Timestamp SeenAt);

/// <inheritdoc cref="CompiledRecord"/>
public record struct CompiledRecordStruct(string DeviceId, Timestamp SeenAt);
