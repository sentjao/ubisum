namespace Ubisum.Kernel.Diagnostics;

/// <summary>
/// The platform's probes (Kernel spec 10.4), in one place for both who open them, <c>MapKernelProbes</c>, and who leaves
/// them out of the request telemetry, <c>AddKernelTelemetry</c>. The same paths are in each app's Bicep.
/// </summary>
public static class ProbePaths
{
    /// <summary>Startup and readiness: "the start is done and we are not stopping".</summary>
    public const string Ready = "/ready";

    /// <summary>Liveness: the process answers.</summary>
    public const string Alive = "/alive";
}
