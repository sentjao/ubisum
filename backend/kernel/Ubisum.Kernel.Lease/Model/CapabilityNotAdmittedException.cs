namespace Ubisum.Kernel.Lease;

/// <summary>
/// This process may not read the capability's data, and never will again (Kernel spec 4.11, the gate): its lease is lost,
/// or it stopped before its gate ever opened. Another process has the capability, or soon will.
/// </summary>
public sealed class CapabilityNotAdmittedException(string message) : Exception(message);
