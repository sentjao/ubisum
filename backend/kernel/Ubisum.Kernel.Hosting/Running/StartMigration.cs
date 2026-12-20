using Microsoft.Extensions.Logging;
using Ubisum.Kernel.Lease;
using Ubisum.Kernel.Storage;

namespace Ubisum.Kernel.Hosting;

/// <summary>
/// The start's migration of one capability (Kernel spec 11.1 items 1–4; plan row 1.12b; the author, 20.12), right after
/// its generation's registration: on the DDL connection, under the migration lock, the generation re-read, then Weasel's
/// delta of the store's objects sorted (<see cref="SchemaChangeSorting"/>) and its expanding part applied in one
/// transaction of the Kernel's own, after the runtime role's default privileges (<see cref="MigrationSession"/>). A
/// refused change refuses the start before anything is written; a failed statement rolls back the whole transaction and
/// fails the start. Marten's own apply is not used: it runs on the runtime role's data source, applies drops, and opens
/// no transaction.
/// </summary>
/// <param name="process">The process: its generation, re-read against, and its identity on the DDL connection.</param>
/// <param name="credentials">The DDL identity's Entra credential: its token taken at each opening.</param>
/// <param name="log">The host's lines, each naming its capability.</param>
/// <param name="time">The lock's pauses (Kernel spec 3.1).</param>
internal sealed class StartMigration(
    HostProcess process,
    IDatabaseCredentials credentials,
    ILogger log,
    TimeProvider time)
{
    /// <summary>The capability's database migrated, or the start refused or failed; nothing is left open.</summary>
    /// <exception cref="StartRefusedException">A newer generation is current, or a change refuses the start.</exception>
    /// <exception cref="InvalidOperationException">A statement failed; the transaction is rolled back.</exception>
    public async Task RunAsync(LeasedCapability capability, CancellationToken cancellationToken)
    {
        await using var session = await MigrationSession.OpenAsync(capability, process, credentials, log, time, cancellationToken);
        var changes = await session.ReadChangesAsync(cancellationToken);
        LogTheOthers(capability.Name, changes);
        ThrowIfRefused(changes);

        var atStart = changes.Where(change => change.Kind == SchemaChangeKind.AtStart).ToList();
        var script = MigrationScript.Of(capability.Database.RuntimeRole, session.Schemas, atStart);
        await session.ApplyAsync(script, "the start's migration", cancellationToken);
        LogTheResult(capability.Name, atStart);
    }

    private static void ThrowIfRefused(IReadOnlyList<SchemaChange> changes)
    {
        var refused = changes.Where(change => change.Kind == SchemaChangeKind.RefusesTheStart).ToList();
        if (refused.Count > 0)
        {
            throw new StartRefusedException(
                $"the model cannot be applied without a manual step (Kernel spec 11.1): {string.Join("; ", refused)}");
        }
    }

    private void LogTheOthers(string capability, IEnumerable<SchemaChange> changes)
    {
        foreach (var change in changes)
        {
            switch (change.Kind)
            {
                case SchemaChangeKind.AtStepZero:
                    log.ChangeLeftForStepZeroInfo(capability, change.Object, change.What);
                    break;
                case SchemaChangeKind.SkippedChange:
                    log.ChangeSkippedWarning(capability, change.Object, change.What);
                    break;
                case SchemaChangeKind.SkippedOther:
                    log.DifferenceSkippedInfo(capability, change.Object, change.What);
                    break;
            }
        }
    }

    private void LogTheResult(string capability, IReadOnlyList<SchemaChange> applied)
    {
        foreach (var change in applied)
        {
            log.ChangeAppliedDebug(capability, change.Object, change.What);
        }

        if (applied.Count > 0)
        {
            log.MigratedInfo(capability, applied.Count);
        }
        else
        {
            log.NoChangesInfo(capability);
        }
    }
}
