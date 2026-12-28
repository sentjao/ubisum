using Ubisum.Device.Protocol.V1;
using Ubisum.Kernel.Protobuf;

namespace Ubisum.Core.Host.Tests;

/// <summary>
/// A device's batch from the internal route to the database and back (HLD 4.6; plan row 1.24): the relay, the
/// grain, the runner and Device connectivity's tables together.
/// </summary>
public sealed class DeviceBatchTests(RunningCore core)
{
    private static readonly (int, string) _done = (200, """{"result":"done"}""");

    private static readonly (int, string) _alreadyDone = (200, """{"result":"already_done"}""");

    [Fact]
    public async Task A_batch_is_committed_and_its_repeat_changes_nothing()
    {
        var device = await core.NewDeviceAsync();
        var batch = DeviceBatches.Of(device, 1, Hello(1), Heartbeat(2));

        var first = await core.SendAsync(batch);
        var repeat = await core.SendAsync(batch);

        Assert.Equal(_done, first);
        Assert.Equal(_alreadyDone, repeat);
        Assert.Equal(["{1,2}"], await core.RangesOfAsync(device));
        Assert.Empty(core.WarningsOf(device));
    }

    /// <summary>The device sends what was not acknowledged in a new batch, with what is new since.</summary>
    [Fact]
    public async Task Items_sent_again_in_a_new_batch_are_taken_once()
    {
        var device = await core.NewDeviceAsync();
        await core.SendAsync(DeviceBatches.Of(device, 1, Hello(1), Heartbeat(2)));

        var again = await core.SendAsync(DeviceBatches.Of(device, 2, Heartbeat(2), Heartbeat(3), Heartbeat(7)));
        var empty = await core.SendAsync(DeviceBatches.Of(device, 3));

        Assert.Equal(_done, again);
        Assert.Equal(_done, empty);
        Assert.Equal(["{1,3,7,7}"], await core.RangesOfAsync(device));
    }

    /// <summary>One grain takes a device's batches one after another, whatever their order of arrival.</summary>
    [Fact]
    public async Task Batches_of_one_new_device_at_once_are_all_taken()
    {
        var device = await core.NewDeviceAsync();

        var answers = await Task.WhenAll(Enumerable
            .Range(1, 5)
            .Select(number => core.SendAsync(DeviceBatches.Of(device, (uint)number, Heartbeat((uint)number)))));

        Assert.All(answers, answer => Assert.Equal(_done, answer));
        Assert.Equal(["{1,5}"], await core.RangesOfAsync(device));
    }

    [Fact]
    public async Task An_item_this_version_does_not_handle_is_taken_with_a_warning()
    {
        var device = await core.NewDeviceAsync();
        var tamper = new Item { Seq = 2, IncidentId = 1, Tamper = new Tamper() };

        var answer = await core.SendAsync(DeviceBatches.Of(device, 1, Heartbeat(1), tamper));

        Assert.Equal(_done, answer);
        Assert.Equal(["{1,2}"], await core.RangesOfAsync(device));
        var warning = Assert.Single(core.WarningsOf(device));
        Assert.Contains("the item 2, a Tamper,", warning, StringComparison.Ordinal);
    }

    /// <summary>
    /// The good items are processed and the batch is acknowledged, so the device does not send the bad ones without end.
    /// </summary>
    [Fact]
    public async Task Bad_items_are_quarantined_and_the_rest_of_the_batch_processed()
    {
        var device = await core.NewDeviceAsync();
        var row = new FaultRow { FaultId = 1, Kind = FaultKind.SafeMode, Count = 1, FaultsInRow = 3 };
        var withoutNumber = new Item { Heartbeat = new StatusReport() };
        var outsideIncident = new Item { Seq = 3, IncidentId = 2, Heartbeat = new StatusReport() };
        outsideIncident.Heartbeat.State = MachineState.Guard;

        var first = await core.SendAsync(
            DeviceBatches.Of(device, 1, withoutNumber, FaultReport(2, 7, row), outsideIncident));
        var again = await core.SendAsync(DeviceBatches.Of(device, 2, outsideIncident, Heartbeat(4)));

        Assert.All([first, again], answer => Assert.Equal(_done, answer));
        Assert.Equal(["{2,4}"], await core.RangesOfAsync(device));
        Assert.Single(await core.FaultReportLinesOfAsync(device));
        Assert.Equal(
            [
                """0 | seq: missing or 0 | {"heartbeat":{}}""",
                """2 | 3 | incident_id: set outside an incident | """
                + """{"seq":3,"incidentId":2,"heartbeat":{"state":"MACHINE_STATE_GUARD"}}""",
            ],
            await core.QuarantineOfAsync(device));
        Assert.Contains(
            core.WarningsOf(device),
            warning => warning.Contains("(incident_id: set outside an incident)", StringComparison.Ordinal));
    }

    /// <summary>A resend comes under a new number, and may say less of a line than the first report did.</summary>
    [Fact]
    public async Task A_fault_reports_lines_are_kept_once_as_first_received()
    {
        var device = await core.NewDeviceAsync();
        var timeout = new FaultRow
        {
            FaultId = 1,
            Kind = FaultKind.OperationTimeout,
            Count = 1,
            Operation = OperationKind.GnssFix,
        };
        var poorer = new FaultRow { FaultId = 1, Kind = FaultKind.OperationTimeout, Count = 1 };
        var later = new FaultRow { FaultId = 2, Kind = FaultKind.SafeMode, Count = 1, FaultsInRow = 3 };

        var first = await core.SendAsync(DeviceBatches.Of(device, 1, Heartbeat(1), FaultReport(2, 7, timeout)));
        var again = await core.SendAsync(DeviceBatches.Of(device, 2, FaultReport(3, 7, poorer, later)));
        var otherRecord = await core.SendAsync(DeviceBatches.Of(device, 3, FaultReport(4, 8, poorer)));

        Assert.All([first, again, otherRecord], answer => Assert.Equal(_done, answer));
        Assert.Equal(["{1,4}"], await core.RangesOfAsync(device));
        Assert.Equal(
            [
                FaultReport(2, 7, timeout).FaultReport,
                FaultReport(3, 7, later).FaultReport,
                FaultReport(4, 8, poorer).FaultReport,
            ],
            await core.FaultReportLinesOfAsync(device));
        Assert.Empty(core.WarningsOf(device));
    }

    /// <summary>
    /// Its good lines are stored, and <c>jsonb</c> does not meet the character it refuses; the bad parts are kept in the
    /// report as it came.
    /// </summary>
    [Fact]
    public async Task A_fault_reports_bad_parts_are_left_out_alone_and_kept_in_the_quarantine()
    {
        var device = await core.NewDeviceAsync();
        var good = new FaultRow { FaultId = 1, Kind = FaultKind.SafeMode, Count = 1, FaultsInRow = 3 };
        var withoutNumber = new FaultRow { Kind = FaultKind.SafeMode, Count = 1 };
        var item = FaultReport(2, 7, withoutNumber, good);
        item.FaultReport.FwVersion = "1.0\0";

        var answer = await core.SendAsync(DeviceBatches.Of(device, 1, item));

        Assert.Equal(_done, answer);
        Assert.Equal([FaultReport(2, 7, good).FaultReport], await core.FaultReportLinesOfAsync(device));
        const string faults = "fault_report.rows[0].fault_id: missing or 0; "
                              + "fault_report.fw_version: \"1.0\\u0000\", with the character U+0000";
        Assert.Equal([$"0 | 2 | {faults} | {item.ForLog()}"], await core.QuarantineOfAsync(device));
        Assert.Contains($"({faults})", Assert.Single(core.WarningsOf(device)), StringComparison.Ordinal);
    }

    /// <summary>A bug of the firmware: no report is chosen, and the batch's other items do not wait for a fix.</summary>
    [Fact]
    public async Task Several_fault_reports_in_a_batch_are_quarantined_and_the_rest_processed()
    {
        var device = await core.NewDeviceAsync();
        var row = new FaultRow { FaultId = 1, Kind = FaultKind.SafeMode, Count = 1, FaultsInRow = 3 };
        var first = FaultReport(1, 7, row);
        var second = FaultReport(3, 8, row);

        var answer = await core.SendAsync(DeviceBatches.Of(device, 1, first, Heartbeat(2), second));

        Assert.Equal(_done, answer);
        Assert.Equal(["{1,3}"], await core.RangesOfAsync(device));
        Assert.Empty(await core.FaultReportLinesOfAsync(device));
        const string several = "more than one FAULT_REPORT in the batch";
        Assert.Equal(
            [$"0 | 1 | {several} | {first.ForLog()}", $"2 | 3 | {several} | {second.ForLog()}"],
            await core.QuarantineOfAsync(device));
        Assert.Equal(2, core.WarningsOf(device).Count);
    }

    private static Item FaultReport(uint seq, uint recordId, params FaultRow[] rows) =>
        new() { Seq = seq, FaultReport = new FaultReport { RecordId = recordId, Rows = { rows } } };

    private static Item Hello(uint seq) =>
        new() { Seq = seq, Hello = new Hello() };

    private static Item Heartbeat(uint seq) =>
        new() { Seq = seq, Heartbeat = new StatusReport() };
}
