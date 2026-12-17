namespace Ubisum.Kernel.Lease;

/// <summary>
/// The lease lost before the replica was admitted (Kernel spec 4.11, the lease, item 6): a failed call on the lease's
/// session, or the heartbeat during the post-lease steps. The session has ended, so the server has freed every lock it
/// held; the process stops processing and exits. Once admitted, a loss is <see cref="AdmittedLease.LeaseLost"/>.
/// </summary>
public sealed class LeaseLostException(string message, Exception? failure = null) : Exception(message, failure);
