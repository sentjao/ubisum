using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class FaultDetailsTests
{
    private static readonly FaultKind[] _kinds =
        [.. Enum.GetValues<FaultKind>().Where(kind => kind != FaultKind.Unspecified)];

    /// <summary>Each detail with every kind that names it (protocol spec 6.6.7).</summary>
    public static TheoryData<FaultRow, FaultKind[]> Details =>
        new()
        {
            { new FaultRow { SourceEvent = (EventType)1 }, [FaultKind.SourceLimit] },
            {
                new FaultRow { Operation = OperationKind.GnssFix },
                [FaultKind.OperationTimeout, FaultKind.ServiceDegraded]
            },
            { new FaultRow { ResetReason = (ResetReason)1 }, [FaultKind.WatchdogReset, FaultKind.PanicReset] },
            { new FaultRow { AwakeLimit = AwakeLimit(_ => { }) }, [FaultKind.AwakeLimit] },
            { new FaultRow { FaultsInRow = 3 }, [FaultKind.SafeMode] },
            { new FaultRow { TimerEntry = TimerEntry.Gnss }, [FaultKind.StaleTimerEntry] },
            { new FaultRow { Contract = ContractId.BeginWhileBusy }, [FaultKind.ContractViolation] },
            {
                new FaultRow { PlatformError = -1 },
                [
                    FaultKind.StorageReadFailed, FaultKind.StorageWriteFailed,
                    FaultKind.SnapshotLost, FaultKind.SnapshotNotWritten,
                ]
            },
            {
                new FaultRow { StateMachineError = StateMachineErrorKind.InvalidAxisPair },
                [FaultKind.StateMachineError]
            },
            {
                new FaultRow { SnapshotFields = new SnapshotFields { Fields = { SnapshotField.State } } },
                [FaultKind.SnapshotPartial]
            },
        };

    [Theory]
    [MemberData(nameof(Details))]
    public void A_detail_is_good_only_with_a_kind_that_names_it(FaultRow row, FaultKind[] itsKinds)
    {
        var goodKinds = _kinds.Where(kind => FaultDetails.IsGood(OfKind(row, kind)));

        Assert.Equal(itsKinds, goodKinds);
    }

    /// <summary>A detail the protocol adds must get its kinds in <see cref="FaultDetails"/>, or it is always bad.</summary>
    [Fact]
    public void Every_detail_of_the_protocol_is_in_the_test_above()
    {
        var tested = Details.Select(data => data.Data.Item1.DetailCase);

        var all = Enum
            .GetValues<FaultRow.DetailOneofCase>()
            .Where(detail => detail != FaultRow.DetailOneofCase.None);
        Assert.Equal(all.Order(), tested.Order());
    }

    [Fact]
    public void A_row_without_a_detail_is_good_of_every_kind() =>
        Assert.All(_kinds, kind => Assert.True(FaultDetails.IsGood(new FaultRow { Kind = kind })));

    [Theory]
    [InlineData(FaultKind.Unspecified)]
    [InlineData((FaultKind)99)]
    public void Of_a_kind_that_is_not_known_any_detail_is_good(FaultKind kind) =>
        Assert.True(FaultDetails.IsGood(new FaultRow { Kind = kind, FaultsInRow = 3 }));

    public static TheoryData<AwakeLimitDetail> IncompleteAwakeLimits =>
        new()
        {
            AwakeLimit(detail => detail.ClearCause()),
            AwakeLimit(detail => detail.ClearState()),
            AwakeLimit(detail => detail.ClearMovement()),
            AwakeLimit(detail => detail.ClearPowerMode()),
            AwakeLimit(detail => detail.Cause = AwakeLimitCause.Unspecified),
        };

    [Theory]
    [MemberData(nameof(IncompleteAwakeLimits))]
    public void An_awake_limit_without_one_of_its_fields_is_bad(AwakeLimitDetail detail) =>
        Assert.False(FaultDetails.IsGood(new FaultRow { Kind = FaultKind.AwakeLimit, AwakeLimit = detail }));

    [Fact]
    public void An_empty_set_of_snapshot_fields_is_bad() =>
        Assert.False(FaultDetails.IsGood(
            new FaultRow { Kind = FaultKind.SnapshotPartial, SnapshotFields = new SnapshotFields() }));

    private static FaultRow OfKind(FaultRow row, FaultKind kind) =>
        new(row) { Kind = kind };

    private static AwakeLimitDetail AwakeLimit(Action<AwakeLimitDetail> change)
    {
        var detail = new AwakeLimitDetail
        {
            Cause = AwakeLimitCause.Idle,
            State = MachineState.Guard,
            Movement = (Movement)1,
            PowerMode = (PowerMode)1,
        };
        change(detail);
        return detail;
    }
}
