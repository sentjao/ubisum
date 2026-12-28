using Google.Protobuf;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity;

/// <summary>The lines of a FAULT_REPORT, each stored and acknowledged by itself (HLD 6.6).</summary>
public static class FaultReportLines
{
    /// <summary>
    /// The report taken apart. A line is a row of the report, and so is each of its two sets, the accumulators and the
    /// degraded services, for each has a <c>fault_id</c> of its own.
    /// </summary>
    public static IReadOnlyList<FaultReportLine> Split(Guid deviceId, DateTimeOffset receivedAt, FaultReport report)
    {
        var lines = report.Rows
            .Select(row => Line(row.FaultId, content => content.Rows.Add(row)))
            .ToList();

        if (report.Accumulators is { } accumulators)
        {
            lines.Add(Line(accumulators.FaultId, content => content.Accumulators = accumulators));
        }

        if (report.Degraded is { } degraded)
        {
            lines.Add(Line(degraded.FaultId, content => content.Degraded = degraded));
        }

        return lines;

        FaultReportLine Line(uint faultId, Action<FaultReport> addLine)
        {
            var content = WithoutLines(report);
            addLine(content);
            return new FaultReportLine(deviceId, report.RecordId, faultId, receivedAt, content.ToByteArray());
        }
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

    private static FaultReport WithoutLines(FaultReport report)
    {
        var rest = report.Clone();
        rest.Rows.Clear();
        rest.Accumulators = null;
        rest.Degraded = null;
        return rest;
    }
}
