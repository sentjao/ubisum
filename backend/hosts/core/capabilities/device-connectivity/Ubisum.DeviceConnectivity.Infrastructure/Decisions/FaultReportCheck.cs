using System.Text.Json;
using Ubisum.Device.Protocol.V1;

namespace Ubisum.DeviceConnectivity.Infrastructure;

/// <summary>
/// The check of a FAULT_REPORT's parts (HLD 6.5): a bad one is left out alone, and the rest of the report is processed.
/// The report as it came is kept beside it. Pure.
/// </summary>
internal sealed class FaultReportCheck
{
    private readonly FaultReportValidator _reportValidator = new();
    private readonly FaultRowValidator _rowValidator = new();

    /// <summary>
    /// The item without its report's bad parts. When the rest cannot be processed, the item is quarantined, and then as
    /// it came: its bad parts are what support looks for.
    /// </summary>
    /// <param name="index">The item's place in its batch.</param>
    /// <param name="item">A FAULT_REPORT with a good header; it stays as it was.</param>
    public ReceivedItem CheckReport(int index, Item item)
    {
        var sound = item.Clone();
        var leftOut = LeaveOutBadParts(sound.FaultReport);
        var brokenRules = _reportValidator
            .Validate(sound.FaultReport)
            .Errors
            .Select(failure => $"{failure.PropertyName}: {failure.ErrorMessage}")
            .ToList();
        if (brokenRules.Count > 0)
        {
            return new ReceivedItem(index, item, Join([.. leftOut, .. brokenRules]));
        }

        return leftOut.Count == 0
            ? new ReceivedItem(index, item, QuarantineReason: null)
            : new ReceivedItem(index, sound, QuarantineReason: null, new LeftOutParts(Join(leftOut), item));
    }

    /// <summary>Each part left out, by its path in the report as it came, with what is wrong with it.</summary>
    private List<string> LeaveOutBadParts(FaultReport report) =>
        [
            .. LeaveOutBadDetails(report),
            .. LeaveOutBadRows(report),
            .. LeaveOutBadSets(report),
            .. LeaveOutBadFwVersion(report),
        ];

    /// <summary>The row stays: its count is a fact without the detail too.</summary>
    private static List<string> LeaveOutBadDetails(FaultReport report)
    {
        var leftOut = new List<string>();
        foreach (var (index, row) in report.Rows.Index())
        {
            if (!FaultDetails.IsGood(row))
            {
                row.ClearDetail();
                leftOut.Add($"fault_report.rows[{index}].detail: incomplete, or not of the row's kind");
            }
        }

        return leftOut;
    }

    private List<string> LeaveOutBadRows(FaultReport report)
    {
        var leftOut = new List<string>();
        var rows = report.Rows.ToList();
        report.Rows.Clear();
        foreach (var (index, row) in rows.Index())
        {
            var failures = _rowValidator.Validate(row).Errors;
            if (failures.Count == 0)
            {
                report.Rows.Add(row);
            }

            leftOut.AddRange(failures.Select(failure =>
                $"fault_report.rows[{index}].{failure.PropertyName}: {failure.ErrorMessage}"));
        }

        return leftOut;
    }

    /// <summary>The accumulators and the degraded services: each is a line, and a line has a number.</summary>
    private static List<string> LeaveOutBadSets(FaultReport report)
    {
        var leftOut = new List<string>();
        if (report.Accumulators is { FaultId: 0 })
        {
            report.Accumulators = null;
            leftOut.Add("fault_report.accumulators.fault_id: missing or 0");
        }

        if (report.Degraded is { FaultId: 0 })
        {
            report.Degraded = null;
            leftOut.Add("fault_report.degraded.fault_id: missing or 0");
        }

        return leftOut;
    }

    /// <summary>
    /// The one string of a report. PostgreSQL's <c>jsonb</c> refuses U+0000, and the lines are good without the version.
    /// Its value is named, as JSON shows it: the firmware with this bug may send no good version at all.
    /// </summary>
    private static List<string> LeaveOutBadFwVersion(FaultReport report)
    {
        if (!report.FwVersion.Contains('\0', StringComparison.Ordinal))
        {
            return [];
        }

        var asItCame = JsonEncodedText.Encode(report.FwVersion);
        report.ClearFwVersion();
        return [$"fault_report.fw_version: \"{asItCame}\", with the character U+0000"];
    }

    private static string Join(List<string> faults) =>
        string.Join("; ", faults);
}
