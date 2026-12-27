namespace Ubisum.Kernel;

/// <summary>
/// The handling did not end, and the same input sent again may well succeed (Kernel spec 4.3, 9.3): a third conflict in
/// a row, a version's or a row's taken key, a commit whose outcome is unknown or which the server rolled back, the
/// handling budget spent, a transient failure of the database before the commit. Safe to repeat with the same
/// <c>Id</c>: if the commit did pass, the repeat is found a duplicate. 503 for an edge's caller (9.2), the retry
/// schedule for a message (9.3).
/// </summary>
public sealed class TransientHandlingException(string message, Exception innerException) : Exception(message, innerException);
