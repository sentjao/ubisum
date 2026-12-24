using Microsoft.AspNetCore.Http;
using Ubisum.Kernel.Wire;

namespace Ubisum.Kernel.Relays;

/// <summary>What a grain answered, in HTTP's terms (Kernel spec 2.8 path 3, item 5; 9.2); pure.</summary>
internal static class HttpAnswers
{
    /// <summary>
    /// 200 with the case in the body, a refusal among them: it is a normal answer. The body is written as the declared
    /// type: by its own type a case would lose its field <c>result</c>.
    /// </summary>
    public static IResult ToHandlingResult(HandlingResult answer) => answer is HandlingResult.KeyReused
        ? InternalProblem.KeyReused
        : TypedResults.Json<HandlingResult>(answer, WireJson.Options);

    /// <summary>200 with the answer in the body.</summary>
    public static IResult ToOwnAnswer<TAnswer>(TAnswer answer)
        where TAnswer : class => TypedResults.Json(answer, WireJson.Options);
}
