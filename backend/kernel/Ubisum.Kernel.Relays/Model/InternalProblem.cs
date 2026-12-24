using System.Diagnostics;
using System.Globalization;
using Microsoft.AspNetCore.Http;
using Microsoft.AspNetCore.Mvc;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// An internal call's answer other than 200: problem details with the <c>traceId</c>, by which support finds the
/// handling (Kernel spec 9.2, 8.2). Never an exception's stack, nor the text of one that is not ours.
/// </summary>
/// <param name="Status">The status code, by which the caller decides: 4xx permanent, 503 sent again.</param>
/// <param name="Type">The problem's kind, fixed: <c>malformed-message</c>.</param>
/// <param name="Detail">What happened, in words.</param>
/// <param name="RetryAfterSeconds">For a 503: when to send the same message again.</param>
internal sealed record InternalProblem(int Status, string Type, string Detail, int? RetryAfterSeconds = null) : IResult
{
    /// <summary>The gate is closed, a handover: the next version is there in a moment (4.11).</summary>
    public static readonly InternalProblem GateClosed = Unavailable("The capability is being handed over.", retryAfterSeconds: 2);

    /// <summary>The handling did not end; the same message with the same <c>Id</c> is safe to send again.</summary>
    public static readonly InternalProblem NotEnded = Unavailable("The handling did not end.", retryAfterSeconds: 5);

    /// <summary>A route only the next version of this host knows: transient, not 404 (9.2).</summary>
    public static readonly InternalProblem UnknownRoute = Unavailable("This version does not know the route.", retryAfterSeconds: 5);

    /// <summary>The idempotency key was used before for another request (4.5); the stored type stays in the log.</summary>
    public static readonly InternalProblem KeyReused = new(
        StatusCodes.Status422UnprocessableEntity, "key-reused", "The message's Id was already used for another request.");

    public static readonly InternalProblem Unexpected = new(
        StatusCodes.Status500InternalServerError, "unexpected", "The handling failed.");

    /// <param name="detail">The refusal's own text, which names what is wrong and never a value.</param>
    public static InternalProblem Malformed(string detail) =>
        new(StatusCodes.Status400BadRequest, "malformed-message", detail);

    public Task ExecuteAsync(HttpContext httpContext)
    {
        if (RetryAfterSeconds is { } seconds)
        {
            httpContext.Response.Headers.RetryAfter = seconds.ToString(CultureInfo.InvariantCulture);
        }

        var details = new ProblemDetails { Status = Status, Type = Type, Detail = Detail };
        details.Extensions["traceId"] = Activity.Current?.TraceId.ToString() ?? httpContext.TraceIdentifier;
        return TypedResults
            .Json(details, WireJson.Options, "application/problem+json", Status)
            .ExecuteAsync(httpContext);
    }

    private static InternalProblem Unavailable(string detail, int retryAfterSeconds) =>
        new(StatusCodes.Status503ServiceUnavailable, "temporarily-unavailable", detail, retryAfterSeconds);
}
