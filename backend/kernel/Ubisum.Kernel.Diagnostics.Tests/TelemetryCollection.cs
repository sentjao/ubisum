namespace Ubisum.Kernel.Diagnostics.Tests;

/// <summary>The tests that listen to the Kernel's static source run one at a time: a listener sees every span.</summary>
[CollectionDefinition(Name, DisableParallelization = true)]
public sealed class TelemetryCollection
{
    public const string Name = "KernelTelemetry";
}
