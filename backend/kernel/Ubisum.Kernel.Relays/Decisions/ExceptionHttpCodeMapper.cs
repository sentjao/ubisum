using Microsoft.AspNetCore.Http;
using Orleans.Runtime;

namespace Ubisum.Kernel.Relays;

/// <summary>The status code of an internal call that ended with an exception (Kernel spec 1.10, 9.2; the author, 24.12); pure.</summary>
internal static class ExceptionHttpCodeMapper
{
    public static int ToStatusCode(Exception failure) => failure switch
    {
        MalformedEnvelopeException or MalformedBodyException => StatusCodes.Status400BadRequest,
        _ when IsTransient(failure) => StatusCodes.Status503ServiceUnavailable,
        _ => StatusCodes.Status500InternalServerError,
    };

    /// <summary>
    /// The same message sent again may well succeed (9.3 item 1): the runner's word, given inside the grain; no answer to
    /// the call in time; a call Orleans did not deliver.
    /// </summary>
    private static bool IsTransient(Exception failure) =>
        failure is TransientHandlingException or TimeoutException or OrleansMessageRejectionException;
}
