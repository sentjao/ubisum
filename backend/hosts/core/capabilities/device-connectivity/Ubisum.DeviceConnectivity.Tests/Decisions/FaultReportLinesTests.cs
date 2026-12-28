using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class FaultReportLinesTests
{
    private static readonly Guid _device = Guid.Parse("0f8fad5b-d9cb-469f-a165-70867728950e");

    private static readonly DateTimeOffset _receivedAt = new(2026, 12, 28, 7, 0, 0, TimeSpan.Zero);

    [Fact]
    public void Each_row_and_each_set_of_a_report_is_a_line()
    {
        var report = new FaultReport
        {
            RecordId = uint.MaxValue,
            Rows = { new FaultRow { FaultId = 1 }, new FaultRow { FaultId = 4 } },
            Accumulators = new FaultAccumulators { FaultId = 2 },
            Degraded = new DegradedServices { FaultId = 3 },
        };

        var lines = FromReport(report);

        Assert.Equal([1, 4, 2, 3], lines.Select(line => line.FaultId));
        Assert.All(lines, line => Assert.Equal(_device, line.DeviceId));
        Assert.All(lines, line => Assert.Equal(uint.MaxValue, line.RecordId));
        Assert.All(lines, line => Assert.Equal(_receivedAt, line.ReceivedAt));
    }

    [Fact]
    public void A_line_keeps_itself_and_what_the_report_says_of_itself()
    {
        var hang = new FaultRow { FaultId = 1, Kind = FaultKind.WatchdogReset, Count = 2 };
        var degraded = new DegradedServices { FaultId = 3, OtherDegrading = true };
        var accumulators = new FaultAccumulators { FaultId = 2, OverflowCount = 5 };

        var lines = FromReport(Report(report =>
        {
            report.Rows.Add(hang);
            report.Accumulators = accumulators;
            report.Degraded = degraded;
        }));

        Assert.Equal(
            [
                Report(report => report.Rows.Add(hang)),
                Report(report => report.Accumulators = accumulators),
                Report(report => report.Degraded = degraded),
            ],
            lines.Select(line => FaultReport.Parser.ParseJson(line.Content)));
    }

    /// <summary>The names are the protocol's, for they are what a query in SQL looks for.</summary>
    [Fact]
    public void A_line_is_a_JSON_with_the_protocols_names()
    {
        var row = new FaultRow
        {
            FaultId = 17,
            Kind = FaultKind.OperationTimeout,
            Count = 4,
            Operation = OperationKind.GnssFix,
        };

        var line = Assert.Single(FromReport(new FaultReport { RecordId = 3, Rows = { row }, FwVersion = "0.1.0" }));

        Assert.Equal(
            """{ "recordId": 3, "rows": [ { "faultId": 17, "kind": "FAULT_KIND_OPERATION_TIMEOUT","""
            + """ "count": 4, "operation": "OPERATION_KIND_GNSS_FIX" } ], "fwVersion": "0.1.0" }""",
            line.Content);
    }

    [Fact]
    public void A_kind_the_protocol_does_not_name_yet_is_kept_by_its_number()
    {
        var row = new FaultRow { FaultId = 1, Kind = (FaultKind)99 };

        var line = Assert.Single(FromReport(new FaultReport { RecordId = 7, Rows = { row } }));

        Assert.Contains("\"kind\": 99", line.Content, StringComparison.Ordinal);
    }

    [Fact]
    public void A_report_without_rows_and_sets_has_no_lines() =>
        Assert.Empty(FromReport(Report(_ => { })));

    [Fact]
    public void Taking_the_lines_does_not_change_the_report()
    {
        var report = Report(report => report.Rows.Add(new FaultRow { FaultId = 1 }));
        var before = report.Clone();

        FromReport(report);

        Assert.Equal(before, report);
    }

    [Fact]
    public void A_line_is_new_when_its_record_and_number_are_not_held()
    {
        var received = FromReport(Rows(recordId: 7, 1, 2)).Concat(FromReport(Rows(recordId: 8, 1)));

        var found = FaultReportLines.FindNew([new FaultLineKey(7, 1)], received);

        Assert.Equal([new FaultLineKey(7, 2), new FaultLineKey(8, 1)], found.Select(line => line.Key));
    }

    [Fact]
    public void Of_two_received_lines_with_one_key_the_first_stays()
    {
        var first = FromReport(Rows(recordId: 7, 1)).Single();
        var second = first with { Content = "{}" };

        Assert.Same(first, Assert.Single(FaultReportLines.FindNew([], [first, second])));
    }

    private static IReadOnlyList<FaultReportLine> FromReport(FaultReport report) =>
        FaultReportLines.FromReport(_device, _receivedAt, report);

    private static FaultReport Rows(uint recordId, params uint[] faultIds) =>
        new() { RecordId = recordId, Rows = { faultIds.Select(id => new FaultRow { FaultId = id }) } };

    private static FaultReport Report(Action<FaultReport> addLines)
    {
        var report = new FaultReport
        {
            RecordId = 7,
            Breadcrumb = new Breadcrumb { EventType = EventType.MotionStarted },
            State = MachineState.Check,
            FwVersion = "1.4.2",
        };
        addLines(report);
        return report;
    }
}
