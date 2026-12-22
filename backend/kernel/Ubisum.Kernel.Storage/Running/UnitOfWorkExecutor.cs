using System.Diagnostics;
using Marten;
using Microsoft.Extensions.Logging;

namespace Ubisum.Kernel.Storage;

/// <summary>
/// The only way to run a unit of work in a capability's store (Kernel spec 5.2; the author, 19.12): one
/// <c>ExecuteAsync</c> begins, runs the owner's work, commits once through Marten and disposes, so a commit can be
/// neither forgotten nor made twice. Bound to the capability by its store's marker and registered with it by
/// <c>AddCapabilityStore&lt;TStore&gt;</c>. Referenced only by the runners' common steps (<c>Ubisum.Kernel.Runners</c>) and the
/// job base (5.12, rule 7).
/// </summary>
/// <typeparam name="TStore">The capability's store marker: <c>IIncidentStore</c>.</typeparam>
public sealed class UnitOfWorkExecutor<TStore>(
    TStore store,
    TimeProvider time,
    ILogger<UnitOfWorkExecutor<TStore>> log)
    where TStore : class, ICapabilityStore
{
    /// <summary>A runner's unit of work: one per input (5.2 item 3).</summary>
    /// <param name="input">The input: its contract type and <c>Id</c> name the place in the log and a nesting.</param>
    /// <param name="work">The owner's work: it only queues into the unit of work (5.3).</param>
    /// <param name="cancellationToken">
    /// The input's handling budget (5.10 item 4): passed to the work and to the commit.
    /// </param>
    /// <returns>The commit's outcome; an exception from <paramref name="work"/> passes unchanged (item 9).</returns>
    /// <exception cref="NestedUnitOfWorkException">The flow is inside a unit of work already.</exception>
    public Task<CommitOutcome> ExecuteAsync<T>(
        Message<T> input,
        Func<UnitOfWork, CancellationToken, Task> work,
        CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(input);
        return RunAsync($"input {typeof(T).FullName} {input.Id}", work, cancellationToken);
    }

    /// <summary>The job base's unit of work: no input, the actor <c>system</c> (5.2 item 3), one at a time.</summary>
    /// <param name="job">The job's name: <c>retention</c>.</param>
    /// <param name="target">What this step of the job works on: <c>heartbeats</c>.</param>
    /// <param name="work">The job's work: it only queues into the unit of work.</param>
    /// <param name="cancellationToken">The step's budget: passed to the work and to the commit.</param>
    /// <returns>The commit's outcome; an exception from <paramref name="work"/> passes unchanged (item 9).</returns>
    /// <exception cref="NestedUnitOfWorkException">The flow is inside a unit of work already.</exception>
    public Task<CommitOutcome> ExecuteAsync(
        string job,
        string target,
        Func<UnitOfWork, CancellationToken, Task> work,
        CancellationToken cancellationToken)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(job);
        ArgumentException.ThrowIfNullOrWhiteSpace(target);
        return RunAsync($"job {job} on {target}", work, cancellationToken);
    }

    /// <summary>
    /// The marker first, so a nested call opens nothing; the session's disposal drops whatever a failed work queued —
    /// nothing reached the database, since the connection is taken only at the commit (item 7).
    /// </summary>
    private async Task<CommitOutcome> RunAsync(
        string place,
        Func<UnitOfWork, CancellationToken, Task> work,
        CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(work);
        var started = time.GetTimestamp();
        using var inside = UnitOfWork.Enter(place);
        await using var session = store.LightweightSession();
        await work(new UnitOfWork(session), cancellationToken);
        var (outcome, commit) = await CommitAsync(session, cancellationToken);
        Log(outcome, place, time.GetElapsedTime(started), commit);
        return outcome;
    }

    /// <summary>Marten's own commit: it takes the connection, begins, sends the batch and commits.</summary>
    private async Task<(CommitOutcome Outcome, TimeSpan Duration)> CommitAsync(
        IDocumentSession session,
        CancellationToken cancellationToken)
    {
        var started = time.GetTimestamp();
        try
        {
            await session.SaveChangesAsync(cancellationToken);
            return (new CommitOutcome.Committed(), time.GetElapsedTime(started));
        }
        catch (Exception exception)
        {
            return (CommitClassification.Of(exception), time.GetElapsedTime(started));
        }
    }

    private void Log(CommitOutcome outcome, string place, TimeSpan duration, TimeSpan commit)
    {
        var capability = TStore.Capability;
        switch (outcome)
        {
            case CommitOutcome.Committed:
                log.CommittedDebug(capability, place, duration.TotalMilliseconds, commit.TotalMilliseconds);
                break;
            case CommitOutcome.VersionConflict conflict:
                log.VersionConflictInfo(
                    capability,
                    place,
                    duration.TotalMilliseconds,
                    commit.TotalMilliseconds,
                    conflict.Exception);
                break;
            case CommitOutcome.Refused refused:
                log.RefusedWarn(
                    capability,
                    place,
                    refused.Server.SqlState,
                    refused.Server.ConstraintName,
                    refused.Server.TableName,
                    duration.TotalMilliseconds,
                    commit.TotalMilliseconds,
                    refused.Exception);
                break;
            case CommitOutcome.Unknown unknown:
                log.CommitOutcomeUnknownWarn(
                    capability,
                    place,
                    duration.TotalMilliseconds,
                    commit.TotalMilliseconds,
                    unknown.Exception);
                break;
            default:
                throw new UnreachableException();
        }
    }
}
