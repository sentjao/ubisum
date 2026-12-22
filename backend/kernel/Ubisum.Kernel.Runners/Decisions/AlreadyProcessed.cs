using System.Diagnostics;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// The answer an input's processed row gives (Kernel spec 4.3 steps 0, 7; 4.5): the same for the row found in the
/// snapshot and for the winner's row after a twin's refusal; pure.
/// </summary>
internal static class AlreadyProcessed
{
    /// <returns>"Already done", or null when there is no row and the input is to be decided.</returns>
    /// <exception cref="KeyReusedException">The row is another request's under the same <c>Id</c>.</exception>
    public static HandlingResult? AnswerOf<T>(ProcessedRow? row, Message<T> input) =>
        ProcessedRow.Check(row, input) switch
        {
            ProcessedCheck.NotProcessed => null,
            ProcessedCheck.AlreadyDone => new HandlingResult.AlreadyDone(),
            ProcessedCheck.KeyReused => throw new KeyReusedException(input.Id, row!.InputType, typeof(T).FullName!),
            _ => throw new UnreachableException(),
        };
}
