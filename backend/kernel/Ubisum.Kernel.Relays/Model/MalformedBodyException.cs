namespace Ubisum.Kernel.Relays;

/// <summary>
/// The body of an internal call is not its contract's JSON, or names no grain: our own caller's bug, permanent, 400, as
/// <see cref="MalformedEnvelopeException"/> is (Kernel spec 9.2). Thrown before any grain. A type of its own, since a
/// <see cref="System.Text.Json.JsonException"/> out of a grain is a bug of the receiver's: 500.
/// </summary>
/// <param name="message">What is wrong, never a value of the body.</param>
/// <param name="innerException">The reader's own refusal, for the log.</param>
internal sealed class MalformedBodyException(string message, Exception? innerException = null)
    : Exception(message, innerException);
