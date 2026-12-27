using System.Diagnostics;
using System.Runtime.ExceptionServices;
using Microsoft.Extensions.Logging;
using Npgsql;
using Ubisum.Kernel.Diagnostics;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Runners;

/// <summary>
/// The life cycle of one input, the same in both runners (Kernel spec 4.3; the author, 22.12): the state loaded in one
/// snapshot, "already processed?", <c>Decide</c>, one commit, the repeat after a conflict, one budget over it all and
/// one outcome line. <c>Runners.Orleans</c> and <c>Runners.Wolverine</c> only take the input in and report the
/// result. It keeps no state between inputs. One per capability, bound to it by its store's marker.
/// </summary>
/// <remarks>
/// The entries take no <see cref="CancellationToken"/>, on purpose: a received input is handled to its end though its
/// sender has left (4.3; 4.11, rule 14). The only token is the budget's, made inside. A test holds it.
/// </remarks>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
public sealed class InputRunner<TStore>(
    StateSnapshots<TStore> snapshots,
    ProcessedMessages<TStore> processed,
    UnitOfWorkExecutor<TStore> executor,
    TableWriters<TStore> tableWriters,
    TimeProvider time,
    ILogger<InputRunner<TStore>> log)
    where TStore : class, ICapabilityStore
{
    /// <summary>One input's budget (5.10 item 4): the load, the decision, the commit and the repeats together.</summary>
    public static readonly TimeSpan HandlingBudget = TimeSpan.FromSeconds(30);

    /// <summary>
    /// How many times one input is decided when its commit meets a conflict, a version's or a row's taken key
    /// (the author, 22.12).
    /// </summary>
    public const int MaxAttempts = 3;

    /// <summary>Handles a command (4.2): it may be refused, and a repeat is answered "already done" before the decider.</summary>
    /// <param name="decider">The stream's decider.</param>
    /// <param name="streamId">The stream the receiving runner set (HLD 7.6): the grain's key.</param>
    /// <param name="input">The command.</param>
    /// <exception cref="TransientHandlingException">Not ended; the same input may be sent again.</exception>
    public Task<HandlingResult> CommandAsync<TState, TEvent, T>(
        IDecider<TState, TEvent> decider,
        Guid streamId,
        Message<T> input)
        where TEvent : notnull =>
        HandleAsync(HandlingOf<TState, object?, TEvent, T>(
            decider,
            (_, _) => Task.FromResult<object?>(null),
            streamId,
            input,
            InputKind.Command));

    /// <summary>Handles a fact (4.2): never refused, a repeat caught by the processed table's key at the commit.</summary>
    /// <param name="decider">The stream's decider.</param>
    /// <param name="streamId">The stream the receiving runner set (HLD 7.6): the grain's key.</param>
    /// <param name="input">The fact.</param>
    /// <exception cref="TransientHandlingException">Not ended; the same input may be sent again.</exception>
    public Task<HandlingResult> FactAsync<TState, TEvent, T>(
        IDecider<TState, TEvent> decider,
        Guid streamId,
        Message<T> input)
        where TEvent : notnull =>
        HandleAsync(HandlingOf<TState, object?, TEvent, T>(
            decider,
            (_, _) => Task.FromResult<object?>(null),
            streamId,
            input,
            InputKind.Fact));

    /// <summary>
    /// Handles a fact whose decision needs table rows too (4.1; the author, 27.12): the device batch (4.10). They are
    /// loaded in the snapshot of the stream's state, and loaded again when the commit meets a conflict.
    /// </summary>
    /// <param name="decider">The stream's decider.</param>
    /// <param name="loader">The capability's loader: which rows.</param>
    /// <param name="streamId">The stream the receiving runner set (HLD 7.6): the grain's key.</param>
    /// <param name="input">The fact.</param>
    /// <exception cref="TransientHandlingException">Not ended; the same input may be sent again.</exception>
    public Task<HandlingResult> FactAsync<TState, TRows, TEvent, T>(
        IRowsDecider<TState, TRows, TEvent> decider,
        IRowsLoader<T, TRows> loader,
        Guid streamId,
        Message<T> input)
        where TEvent : notnull
    {
        ArgumentNullException.ThrowIfNull(loader);
        return HandleAsync(HandlingOf(
            decider,
            (reader, cancellationToken) => loader.LoadAsync(reader, input, cancellationToken),
            streamId,
            input,
            InputKind.Fact));
    }

    private static Handling<TState, TRows, TEvent, T> HandlingOf<TState, TRows, TEvent, T>(
        IDecider<TState, TEvent, DecisionContext<TRows>> decider,
        Func<ISnapshotReader, CancellationToken, Task<TRows>> loadRowsAsync,
        Guid streamId,
        Message<T> input,
        InputKind kind)
        where TEvent : notnull
    {
        ArgumentNullException.ThrowIfNull(decider);
        ArgumentNullException.ThrowIfNull(input);
        ArgumentOutOfRangeException.ThrowIfEqual(streamId, Guid.Empty);
        return new(decider, loadRowsAsync, streamId, input, kind);
    }

    /// <summary>The span and the outcome line around the handling: one of each per input, whatever its end (8.2).</summary>
    private async Task<HandlingResult> HandleAsync<TState, TRows, TEvent, T>(
        Handling<TState, TRows, TEvent, T> handling)
        where TEvent : notnull
    {
        var started = time.GetTimestamp();
        using var activity = KernelTelemetry.StartHandling(TStore.Capability, handling.Input);
        try
        {
            var result = await HandleInBudgetAsync(handling);
            var outcome = result.ToOutcome();
            activity.SetOutcome(outcome);
            LogAnswer(handling.Input, result, outcome, time.GetElapsedTime(started));
            return result;
        }
        catch (Exception failure)
        {
            activity.SetFailure(failure);
            LogFailure(handling.Input, time.GetElapsedTime(started), failure);
            throw;
        }
    }

    private async Task<HandlingResult> HandleInBudgetAsync<TState, TRows, TEvent, T>(
        Handling<TState, TRows, TEvent, T> handling)
        where TEvent : notnull
    {
        using var budget = new CancellationTokenSource(HandlingBudget, time);
        try
        {
            return await DecideUntilCommittedAsync(handling, budget.Token);
        }
        catch (OperationCanceledException cut) when (budget.IsCancellationRequested)
        {
            throw new TransientHandlingException(
                $"The handling of {handling.Input.Id} was cut by its budget of {HandlingBudget} (Kernel spec 5.10)", cut);
        }
        catch (Exception failure) when (failure is not TransientHandlingException && failure.IsTransientFailure())
        {
            throw new TransientHandlingException(
                $"The handling of {handling.Input.Id} met a transient failure of the database "
                + $"({failure.ServerSqlState() ?? "no answer from the server"})",
                failure);
        }
    }

    /// <summary>
    /// A conflict is decided again at once, from step 0 on a fresh snapshot and with no pause: it appears only once the
    /// other writer has committed. Nothing else is repeated here.
    /// </summary>
    private async Task<HandlingResult> DecideUntilCommittedAsync<TState, TRows, TEvent, T>(
        Handling<TState, TRows, TEvent, T> handling,
        CancellationToken cancellationToken)
        where TEvent : notnull
    {
        Exception? conflict = null;
        for (var attempt = 0; attempt < MaxAttempts; attempt++)
        {
            var (processedRow, stream, rows) = await LoadAsync(handling, cancellationToken);
            if (AlreadyProcessed.AnswerOf(processedRow, handling.Input) is { } answer)
            {
                return answer;
            }

            var (result, outcome) = await DecideAndCommitAsync(handling, stream, rows, cancellationToken);
            conflict = ConflictIn(outcome);
            if (conflict is null)
            {
                return await AnswerAsync(result, outcome, handling.Input, cancellationToken);
            }
        }

        throw new TransientHandlingException(
            $"{handling.Input.Id} met a conflict, a version's or a row's taken key, "
            + $"in each of its {MaxAttempts} attempts (Kernel spec 4.3)",
            conflict!);
    }

    /// <summary>
    /// A version conflict or a row's taken key: either way another input has changed what the decision was made on. Two
    /// batches of a new device at once both find no row and insert it, and the second is to be decided on the first's.
    /// </summary>
    private Exception? ConflictIn(CommitOutcome outcome) =>
        outcome switch
        {
            CommitOutcome.VersionConflict conflict => conflict.Exception,
            CommitOutcome.Refused refused when tableWriters.IsTakenKey(refused) => refused.Exception,
            _ => null,
        };

    /// <summary>
    /// Steps 0 and 1: the decision's whole base, seen at one moment. A fact's processed row is not read: its repeat is
    /// caught by the table's key at the commit.
    /// </summary>
    private async Task<(ProcessedRow? Processed, LoadedStream Stream, TRows Rows)>
        LoadAsync<TState, TRows, TEvent, T>(
            Handling<TState, TRows, TEvent, T> handling,
            CancellationToken cancellationToken)
        where TEvent : notnull
    {
        await using var snapshot = await snapshots.OpenAsync(cancellationToken);
        var row = handling.Kind == InputKind.Command
            ? await processed.ReadAsync(snapshot.Connection, handling.Input.Id, cancellationToken)
            : null;
        var stream = await snapshot.LoadStreamAsync(handling.StreamId, cancellationToken);
        return (row, stream, await handling.LoadRowsAsync(snapshot, cancellationToken));
    }

    /// <summary>
    /// Steps 2 to 6. The decider runs inside the unit of work, so that a decider which reads or begins another is
    /// refused (5.2, 5.3); a refusal queues nothing, and the commit of nothing takes no connection.
    /// </summary>
    private async Task<(HandlingResult Result, CommitOutcome Outcome)>
        DecideAndCommitAsync<TState, TRows, TEvent, T>(
            Handling<TState, TRows, TEvent, T> handling,
            LoadedStream stream,
            TRows rows,
            CancellationToken cancellationToken)
        where TEvent : notnull
    {
        HandlingResult? result = null;
        var outcome = await executor.ExecuteAsync(
            handling.Input,
            (unitOfWork, _) =>
            {
                result = DecideInto(unitOfWork, handling, stream, rows);
                return Task.CompletedTask;
            },
            cancellationToken);
        return (result ?? throw new UnreachableException(), outcome);
    }

    private HandlingResult DecideInto<TState, TRows, TEvent, T>(
        UnitOfWork unitOfWork,
        Handling<TState, TRows, TEvent, T> handling,
        LoadedStream stream,
        TRows rows)
        where TEvent : notnull
    {
        var newStreamIds = new NewStreamIds(time);
        var context = new DecisionContext<TRows>(
            handling.Input,
            handling.StreamId,
            handling.Kind,
            newStreamIds.Next,
            rows);
        var state = StateFolding.StateOf(handling.Decider, stream.Events);
        var decision = handling.Decider.Decide(state, handling.Input, context);
        var result = decision.ToHandlingResult(handling.Kind);
        if (decision is Accepted<TEvent> accepted)
        {
            Queue(unitOfWork, StreamCommits.Of(accepted, stream, newStreamIds.Given));
            // Before the rows: a repeat meets its twin's processed Id first, and not the key of a row they both insert.
            processed.Record(unitOfWork, handling.Input, handling.StreamId.ToString());
            Queue(unitOfWork, accepted.RowChanges);
        }

        return result;
    }

    private static void Queue(UnitOfWork unitOfWork, IReadOnlyList<StreamCommit> commits)
    {
        foreach (var commit in commits)
        {
            if (commit.Events.Count > 0)
            {
                unitOfWork.Append(commit.StreamId, commit.LoadedVersion, commit.Events);
            }
            else
            {
                unitOfWork.ConfirmVersion(commit.StreamId, commit.LoadedVersion);
            }
        }
    }

    /// <summary>Each row by its table's writer, found by the row's type, which only the change itself knows.</summary>
    private void Queue(UnitOfWork unitOfWork, IReadOnlyList<RowChange> changes)
    {
        var writer = new RowChangeWriter<TStore>(tableWriters, unitOfWork);
        foreach (var change in changes)
        {
            change.WriteTo(writer);
        }
    }

    /// <summary>Step 7, without the conflicts: the answer, or the failure as an exception (9.2).</summary>
    private async Task<HandlingResult> AnswerAsync<T>(
        HandlingResult result,
        CommitOutcome outcome,
        Message<T> input,
        CancellationToken cancellationToken)
    {
        switch (outcome)
        {
            case CommitOutcome.Committed:
                return result;
            case CommitOutcome.Refused twin when ProcessedRow.IsTwin(twin):
                return await AnswerOfTwinAsync(input, twin, cancellationToken);
            case CommitOutcome.Refused { Server.SqlState: PostgresErrorCodes.SerializationFailure
                or PostgresErrorCodes.DeadlockDetected } refused:
                throw new TransientHandlingException(
                    $"The commit of {input.Id} was rolled back by the server ({refused.Server.SqlState})", refused.Exception);
            case CommitOutcome.Refused refused:
                ExceptionDispatchInfo.Throw(refused.Exception);
                throw new UnreachableException();
            case CommitOutcome.Unknown unknown:
                throw new TransientHandlingException(
                    $"The outcome of the commit of {input.Id} is unknown; sent again with the same Id, it is found a "
                    + "duplicate if it did commit (Kernel spec 4.3 step 7)",
                    unknown.Exception);
            default:
                throw new UnreachableException();
        }
    }

    /// <summary>A twin committed first: the winner's row is read and compared as in step 0.</summary>
    private async Task<HandlingResult> AnswerOfTwinAsync<T>(
        Message<T> input,
        CommitOutcome.Refused twin,
        CancellationToken cancellationToken)
    {
        await using var snapshot = await snapshots.OpenAsync(cancellationToken);
        var winner = await processed.ReadAsync(snapshot.Connection, input.Id, cancellationToken);
        return AlreadyProcessed.AnswerOf(winner, input)
               ?? throw new TransientHandlingException($"The row of {input.Id}'s twin is gone", twin.Exception);
    }

    /// <summary>The outcome line; a reused key's is a <c>Warning</c> with the stored type, for it is the app's bug (4.5).</summary>
    private void LogAnswer<T>(Message<T> input, HandlingResult result, Outcome outcome, TimeSpan elapsed)
    {
        if (result is HandlingResult.KeyReused reused)
        {
            log.KeyReusedWarn(
                TStore.Capability,
                typeof(T).FullName!,
                input.Id.Value,
                input.CorrelationId.Value,
                input.CausationId.Value,
                input.Actor.ToString(),
                outcome,
                elapsed,
                reused.StoredType);
        }
        else
        {
            log.Handled(TStore.Capability, input, outcome, elapsed);
        }
    }

    private void LogFailure<T>(Message<T> input, TimeSpan elapsed, Exception failure) =>
        log.HandlingFailedWarn(
            TStore.Capability,
            typeof(T).FullName!,
            input.Id.Value,
            input.CorrelationId.Value,
            input.CausationId.Value,
            input.Actor.ToString(),
            elapsed,
            failure);
}
