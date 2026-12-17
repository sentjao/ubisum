namespace Ubisum.Kernel.Lease;

/// <summary>
/// The start must fail: the replica's generation may not run (Kernel spec 4.11, "The generation", item 4) — a
/// <c>Critical</c> line, <c>SystemFault</c>, exit; it never becomes ready.
/// </summary>
public sealed class StartRefusedException(string message) : Exception(message);
