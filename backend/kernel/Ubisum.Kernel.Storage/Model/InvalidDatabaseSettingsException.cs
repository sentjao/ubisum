namespace Ubisum.Kernel.Storage;

/// <summary>
/// A capability's database section cannot be used: the start is refused. Its message names the section's configuration
/// path (Kernel spec 5.7; the author, 19.12).
/// </summary>
public sealed class InvalidDatabaseSettingsException(string message) : Exception(message);
