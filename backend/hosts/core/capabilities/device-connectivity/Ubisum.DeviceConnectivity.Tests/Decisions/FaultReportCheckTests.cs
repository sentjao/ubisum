using Ubisum.Device.Protocol.V1;
using Ubisum.DeviceConnectivity.Infrastructure;

namespace Ubisum.DeviceConnectivity.Tests;

public sealed class FaultReportCheckTests
{
    private readonly FaultReportCheck _check = new();

    [Fact]
    public void A_good_report_stays_whole()
    {
        var item = Report(_ => { });

        var received = _check.CheckReport(3, item);

        Assert.Equal(new ReceivedItem(3, item, null), received);
    }

    public static TheoryData<Action<FaultReport>, Action<FaultReport>, string> BadParts =>
        new()
        {
            { report => report.Rows[0].ClearFaultId(), DropFirstRow, "rows[0].fault_id: missing or 0" },
            { report => report.Rows[0].FaultId = 0, DropFirstRow, "rows[0].fault_id: missing or 0" },
            { report => report.Rows[0].ClearKind(), DropFirstRow, "rows[0].kind: missing" },
            { report => report.Rows[0].ClearCount(), DropFirstRow, "rows[0].count: missing" },
            {
                report => report.Rows[1].TimerEntry = TimerEntry.Gnss,
                report => report.Rows[1].ClearDetail(),
                "rows[1].detail: incomplete, or not of the row's kind"
            },
            {
                report => report.Accumulators.FaultId = 0,
                report => report.Accumulators = null,
                "accumulators.fault_id: missing or 0"
            },
            {
                report => report.Degraded.ClearFaultId(),
                report => report.Degraded = null,
                "degraded.fault_id: missing or 0"
            },
            {
                report => report.FwVersion = "0.1\0",
                report => report.ClearFwVersion(),
                "fw_version: \"0.1\\u0000\", with the character U+0000"
            },
        };

    [Theory]
    [MemberData(nameof(BadParts))]
    public void A_bad_part_is_left_out_alone(
        Action<FaultReport> spoil,
        Action<FaultReport> leaveOut,
        string leftOut)
    {
        var received = _check.CheckReport(0, Report(spoil));

        var parts = new LeftOutParts($"fault_report.{leftOut}", ItemAsItCame: Report(spoil));
        Assert.Equal(new ReceivedItem(0, Report(leaveOut), null, parts), received);
    }

    /// <summary>Taking a row out moves the ones after it; the paths are those of the report as it came.</summary>
    [Fact]
    public void Every_bad_part_is_named_by_its_place_in_the_report_as_it_came()
    {
        var item = Report(report =>
        {
            report.Rows[0].ClearKind();
            report.Rows[1].ClearFaultId();
            report.Rows[1].ClearCount();
        });

        var received = _check.CheckReport(0, item);

        Assert.Equal(
            "fault_report.rows[0].kind: missing; fault_report.rows[1].fault_id: missing or 0; "
            + "fault_report.rows[1].count: missing",
            received.LeftOut?.Reason);
    }

    /// <summary>A kind of 0 is one this version does not know, and a count of 0 is a count.</summary>
    [Fact]
    public void A_row_with_zeros_in_its_kind_and_count_is_kept()
    {
        var item = Report(report => report.Rows.Add(new FaultRow { FaultId = 9, Kind = 0, Count = 0 }));

        var received = _check.CheckReport(0, item);

        Assert.Equal(new ReceivedItem(0, item, null), received);
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public void A_report_without_its_record_is_quarantined(bool isZero)
    {
        var item = Report(report =>
        {
            report.ClearRecordId();
            if (isZero)
            {
                report.RecordId = 0;
            }
        });

        var received = _check.CheckReport(0, item);

        Assert.Equal(new ReceivedItem(0, item, "fault_report.record_id: missing or 0"), received);
    }

    /// <summary>The quarantine keeps the report as it came: the bad parts are what support looks for.</summary>
    [Fact]
    public void A_report_left_without_a_line_is_quarantined_as_it_came()
    {
        var item = new Item
        {
            Seq = 5,
            FaultReport = new FaultReport { RecordId = 7, Rows = { new FaultRow { FaultId = 1, Count = 2 } } },
        };
        var asItCame = item.Clone();

        var received = _check.CheckReport(0, item);

        Assert.Equal(
            new ReceivedItem(
                0,
                asItCame,
                "fault_report.rows[0].kind: missing; fault_report: without a good line"),
            received);
    }

    private static void DropFirstRow(FaultReport report) =>
        report.Rows.RemoveAt(0);

    private static Item Report(Action<FaultReport> change)
    {
        var report = new FaultReport
        {
            RecordId = 7,
            Rows =
            {
                new FaultRow { FaultId = 1, Kind = FaultKind.SafeMode, Count = 1, FaultsInRow = 3 },
                new FaultRow { FaultId = 2, Kind = FaultKind.PanicReset, Count = 4 },
            },
            Accumulators = new FaultAccumulators { FaultId = 3, OverflowCount = 1 },
            Degraded = new DegradedServices { FaultId = 4 },
            FwVersion = "0.1.0",
        };
        change(report);
        return new Item { Seq = 5, FaultReport = report };
    }
}
