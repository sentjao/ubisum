namespace Ubisum.Kernel.Lease;

/// <summary>One session the reaper ended, or found gone, or could not see go within its wait (4.11, the reaper).</summary>
public sealed record ReapedSession(string ApplicationName, int Pid, string Outcome);
