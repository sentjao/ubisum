using Google.Protobuf;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>The lines of a FAULT_REPORT, each stored and acknowledged by itself (HLD 6.6).</summary>
public static class FaultReportLines
{
    /// <summary>
    /// The lines of a device's report. A line is a row of the report, and so is each of its two sets, the accumulators
    /// and the degraded services, for each has a <c>fault_id</c> of its own.
    /// </summary>
    public static IReadOnlyList<FaultReportLine> FromReport(
        Guid deviceId,
        DateTimeOffset receivedAt,
        FaultReport report)
    {
        var lines = new List<FaultReportLine>();
        AddRowLines(lines, deviceId, receivedAt, report);
        AddAccumulatorsLine(lines, deviceId, receivedAt, report);
        AddDegradedLine(lines, deviceId, receivedAt, report);
        return lines;
    }

    /// <summary>
    /// The lines not held yet, each once: of two with one key the first stays. A line already held is not compared.
    /// </summary>
    public static IReadOnlyList<FaultReportLine> FindNew(
        IReadOnlyList<FaultLineKey> held,
        IEnumerable<FaultReportLine> received) =>
        received
            .ExceptBy(held, line => line.Key)
            .ToList();

    private static void AddRowLines(
        List<FaultReportLine> lines,
        Guid deviceId,
        DateTimeOffset receivedAt,
        FaultReport report)
    {
        foreach (var row in report.Rows)
        {
            lines.Add(CreateLine(
                deviceId,
                receivedAt,
                report,
                row.FaultId,
                content => content.Rows.Add(row)));
        }
    }

    private static void AddAccumulatorsLine(
        List<FaultReportLine> lines,
        Guid deviceId,
        DateTimeOffset receivedAt,
        FaultReport report)
    {
        if (report.Accumulators is { } accumulators)
        {
            lines.Add(CreateLine(
                deviceId,
                receivedAt,
                report,
                accumulators.FaultId,
                content => content.Accumulators = accumulators));
        }
    }

    private static void AddDegradedLine(
        List<FaultReportLine> lines,
        Guid deviceId,
        DateTimeOffset receivedAt,
        FaultReport report)
    {
        if (report.Degraded is { } degraded)
        {
            lines.Add(CreateLine(
                deviceId,
                receivedAt,
                report,
                degraded.FaultId,
                content => content.Degraded = degraded));
        }
    }

    /// <summary>One line, its content a copy of the report without the other lines.</summary>
    /// <param name="deviceId">The device.</param>
    /// <param name="receivedAt">When the batch came to the Gateway.</param>
    /// <param name="report">The report the line is from.</param>
    /// <param name="faultId">The line's number in the device's fault record.</param>
    /// <param name="addLine">Puts the line into the copy, which has none yet.</param>
    private static FaultReportLine CreateLine(
        Guid deviceId,
        DateTimeOffset receivedAt,
        FaultReport report,
        uint faultId,
        Action<FaultReport> addLine)
    {
        var content = CopyWithoutLines(report);
        addLine(content);
        var json = JsonFormatter.Default.Format(content);
        return new FaultReportLine(deviceId, report.RecordId, faultId, receivedAt, json);
    }

    private static FaultReport CopyWithoutLines(FaultReport report)
    {
        var copy = report.Clone();
        copy.Rows.Clear();
        copy.Accumulators = null;
        copy.Degraded = null;
        return copy;
    }
}
