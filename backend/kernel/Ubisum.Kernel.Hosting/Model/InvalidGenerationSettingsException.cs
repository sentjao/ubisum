namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The process's generation cannot be read from the host's configuration: the start is refused at the first
/// <c>AddCapability</c>. Its message names the key (Kernel spec 4.11, "The generation"; the author, 19.12).
/// </summary>
public sealed class InvalidGenerationSettingsException(string message) : Exception(message);
