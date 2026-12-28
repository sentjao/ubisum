using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>The detail of a FAULT_REPORT's row: what the row says besides its kind and its count (HLD 6.5); pure.</summary>
public static class FaultDetails
{
    /// <summary>
    /// Whether the row's detail can be read: the row has none, or has the one its kind names, complete. The device sends
    /// none when its firmware does not know the detail, as after a rollback. Of a kind this version does not know any
    /// detail is good.
    /// </summary>
    public static bool IsGood(FaultRow row) =>
        row.DetailCase == FaultRow.DetailOneofCase.None
        || !IsKnown(row.Kind)
        || (IsOfItsKind(row) && IsComplete(row));

    /// <summary>An enum's 0 is read as unknown (HLD 6.5).</summary>
    private static bool IsKnown(FaultKind kind) =>
        kind != FaultKind.Unspecified && Enum.IsDefined(kind);

    private static bool IsOfItsKind(FaultRow row) =>
        row.DetailCase switch
        {
            FaultRow.DetailOneofCase.SourceEvent => row.Kind is FaultKind.SourceLimit,
            FaultRow.DetailOneofCase.Operation => row.Kind is FaultKind.OperationTimeout or FaultKind.ServiceDegraded,
            FaultRow.DetailOneofCase.ResetReason => row.Kind is FaultKind.WatchdogReset or FaultKind.PanicReset,
            FaultRow.DetailOneofCase.AwakeLimit => row.Kind is FaultKind.AwakeLimit,
            FaultRow.DetailOneofCase.FaultsInRow => row.Kind is FaultKind.SafeMode,
            FaultRow.DetailOneofCase.TimerEntry => row.Kind is FaultKind.StaleTimerEntry,
            FaultRow.DetailOneofCase.Contract => row.Kind is FaultKind.ContractViolation,
            FaultRow.DetailOneofCase.PlatformError => row.Kind
                is FaultKind.StorageReadFailed
                or FaultKind.StorageWriteFailed
                or FaultKind.SnapshotLost
                or FaultKind.SnapshotNotWritten,
            FaultRow.DetailOneofCase.StateMachineError => row.Kind is FaultKind.StateMachineError,
            FaultRow.DetailOneofCase.SnapshotFields => row.Kind is FaultKind.SnapshotPartial,
            _ => false,
        };

    /// <summary>Only two details are messages of their own, which can come with a field missing.</summary>
    private static bool IsComplete(FaultRow row) =>
        row.DetailCase switch
        {
            FaultRow.DetailOneofCase.AwakeLimit => IsComplete(row.AwakeLimit),
            FaultRow.DetailOneofCase.SnapshotFields => row.SnapshotFields.Fields.Count > 0,
            _ => true,
        };

    /// <summary>A field that is not set reads as <c>Unspecified</c>, which the device never sends.</summary>
    private static bool IsComplete(AwakeLimitDetail detail) =>
        detail.Cause != AwakeLimitCause.Unspecified
        && detail.State != MachineState.Unspecified
        && detail.Movement != Movement.Unspecified
        && detail.PowerMode != PowerMode.Unspecified;
}
