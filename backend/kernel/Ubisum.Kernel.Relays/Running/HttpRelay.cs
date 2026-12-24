using System.Text.Json;
using Microsoft.AspNetCore.Http;
using Microsoft.Extensions.Logging;
using Orleans;
using Ubisum.Kernel.Edge;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Relays;

/// <summary>
/// One link's relay (Kernel spec 1.10): an internal HTTP call to a grain and its answer back. It translates and
/// decides nothing, keeps nothing and never changes the envelope; one per link, held by its route. In order: the message
/// from the headers and the body, the grain's key, the gate, the grain. So a bad request gets its 400 whatever the gate
/// says. As the top handler of its path it answers every failure by 9.2 and writes its line. The caller's token is not
/// checked yet: plan row 1.28a, before the first deployment.
/// </summary>
/// <param name="capability">The capability's name, for the lines.</param>
/// <param name="key">The grain's key from the message.</param>
/// <param name="call">The grain's method.</param>
/// <param name="toHttp">The grain's answer in HTTP's terms.</param>
/// <param name="admission">The capability's gate.</param>
/// <param name="grains">The silo's grains: only a relay reaches them (1.11 rule 2).</param>
/// <param name="log">The relays' lines.</param>
internal sealed class HttpRelay<TBody, TGrain, TAnswer>(
    string capability,
    Func<Message<TBody>, Guid?> key,
    Func<TGrain, Message<TBody>, Task<TAnswer>> call,
    Func<TAnswer, IResult> toHttp,
    ICapabilityAdmission admission,
    IGrainFactory grains,
    ILogger log)
    where TGrain : IGrainWithGuidKey
{
    /// <summary>The route's handler. The answer is written outside the catch: a caller gone by then is no failure of the handling.</summary>
    public async Task HandleAsync(HttpContext http)
    {
        var answer = await AnswerAsync(http);
        await answer.ExecuteAsync(http);
    }

    private async Task<IResult> AnswerAsync(HttpContext http)
    {
        try
        {
            var message = await ReadMessageAsync(http.Request, http.RequestAborted);
            var grainKey = KeyOf(message);
            return admission.IsOpen
                ? toHttp(await call(grains.GetGrain<TGrain>(grainKey), message))
                : AnswerAtClosedGate(message);
        }
        catch (OperationCanceledException) when (http.RequestAborted.IsCancellationRequested)
        {
            return Results.Empty;   // The caller has gone while its body was read: nobody to answer, nothing handled.
        }
        catch (Exception failure)
        {
            return AnswerToFailure(failure);
        }
    }

    /// <summary>
    /// First every header, then the body (2.8 path 3). The envelope's contract version waits for the <c>Up</c> steps
    /// (6.6), which stand between the two; until then only version 1 starts, and a newer one is read as it is.
    /// </summary>
    private static async Task<Message<TBody>> ReadMessageAsync(HttpRequest request, CancellationToken cancellationToken)
    {
        var envelope = request.Headers.ReadEnvelope();
        var body = await ReadBodyAsync(request.Body, cancellationToken);
        return envelope.ToMessage(body);
    }

    private static async Task<TBody> ReadBodyAsync(Stream body, CancellationToken cancellationToken)
    {
        try
        {
            return await JsonSerializer.DeserializeAsync<TBody>(body, WireJson.Options, cancellationToken)
                   ?? throw new MalformedBodyException($"The body is null, not {typeof(TBody).Name}'s JSON.");
        }
        catch (JsonException refused)
        {
            throw new MalformedBodyException($"The body is not {typeof(TBody).Name}'s JSON.", refused);
        }
    }

    /// <summary>Every field of a contract may be absent (6.6), so the key too.</summary>
    private Guid KeyOf(Message<TBody> message) =>
        key(message) is { } value && value != Guid.Empty
            ? value
            : throw new MalformedBodyException($"{typeof(TBody).Name} has no key of its grain.");

    /// <summary>
    /// A handover (4.11): the grain is not touched. Nothing is stored yet, so the message is handled only when its caller
    /// sends it again; slice 2 writes it into the capability's durable queue here, before the same answer.
    /// </summary>
    private InternalProblem AnswerAtClosedGate(Message message)
    {
        log.GateClosedInfo(capability, typeof(TBody).Name, message.Id.Value);
        return InternalProblem.GateClosed;
    }

    private InternalProblem AnswerToFailure(Exception failure)
    {
        switch (ExceptionHttpCodeMapper.ToStatusCode(failure))
        {
            case StatusCodes.Status400BadRequest:
                log.MalformedMessageError(capability, typeof(TBody).Name, failure);
                return InternalProblem.Malformed(failure.Message);   // Ours, and it names no value.
            case StatusCodes.Status503ServiceUnavailable:
                log.TransientFailureWarning(capability, typeof(TBody).Name, failure);
                return InternalProblem.NotEnded;
            default:
                log.UnexpectedFailureError(capability, typeof(TBody).Name, failure);
                return InternalProblem.Unexpected;
        }
    }
}
